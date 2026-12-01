/*
 * Copyright (C) 2026 Zhou Qiankang <wszqkzqk@qq.com>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 *
 * This file is part of PvZ-Portable.
 *
 * PvZ-Portable is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * PvZ-Portable is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with PvZ-Portable. If not, see <https://www.gnu.org/licenses/>.
 */

#define GLAD_GLES2_IMPLEMENTATION
#include "graphics/GLPlatform.h"

#include <SDL3/SDL.h>

#include "graphics/DisplayLayout.h"
#include "graphics/GLInterface.h"
#include "graphics/GLImage.h"
#include "graphics/Graphics.h"
#include "graphics/MemoryImage.h"
#include "widget/WidgetManager.h"
#include "SexyAppBase.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>
#include <memory>

constexpr const int MAX_VERTICES = 16384;

#ifndef GL_FRAMEBUFFER_SRGB
#define GL_FRAMEBUFFER_SRGB 0x8DB9 // Not in GLES 2.0 headers, but needed to disable sRGB on Windows.
#endif

using namespace Sexy;

bool gDesktopGLFallback = false;

static inline uint32_t ArgbToRgba(uint32_t argb) noexcept
{
	uint32_t abgr = (argb & 0xFF00FF00u)
					| ((argb >> 16) & 0x000000FFu)
					| ((argb << 16) & 0x00FF0000u);
	return ToLE32(abgr);
}

static inline uint32_t RgbaToArgb(uint32_t rgba) noexcept
{
	uint32_t abgr = FromLE32(rgba);
	return (abgr & 0xFF00FF00u)
		| ((abgr >> 16) & 0x000000FFu)
		| ((abgr << 16) & 0x00FF0000u);
}

static inline uint32_t VertexColor(uint32_t triVertexColor, uint32_t fallback) noexcept
{
	return triVertexColor ? ArgbToRgba(triVertexColor) : fallback;
}

static inline uint32_t GetColorFromTriVertex(const TriVertex& v, uint32_t c) noexcept { return VertexColor(v.color, c); }

static int gMinTextureWidth;
static int gMinTextureHeight;
static int gMaxTextureWidth;
static int gMaxTextureHeight;
static int gSupportedPixelFormats;
static bool gTextureSizeMustBePow2;
static int MAX_TEXTURE_SIZE;
static bool gLinearFilter = false;

static std::vector<GLVertex> gVertices;
static int gNumVertices;
static int gPrimitiveStart;
static GLenum gVertexMode;
static GLuint gProgram;
static GLuint gVbo;
static GLint gUfViewProjMtx, gUfTexture, gUfUseTexture, gUfUvBounds, gUfClampUvEnabled, gUfMixedBlend;

// Post-process programs for iOS Retina output (ambient blur + CAS sharpening + safe fallback)
static GLuint gPresentVbo = 0;
static GLuint gPresentProgram = 0;
static GLint gUfPresentTex = -1, gUfPresentTexelSize = -1, gUfPresentSharpen = -1, gUfPresentEdgeFeather = -1;
static GLuint gBlurProgram = 0;
static GLint gUfBlurTex = -1, gUfBlurUvRect = -1, gUfBlurDir = -1, gUfBlurApplyGrading = -1, gUfBlurBrightness = -1, gUfBlurMainRectUv = -1;
static GLuint gFallbackPresentProgram = 0;
static GLint gUfFallbackTex = -1, gUfFallbackUvRect = -1, gUfFallbackBrightness = -1;

struct GfxDrawState
{
	GLuint texture = 0;
	GLenum blendSrc = GL_SRC_ALPHA;
	GLenum blendDst = GL_ONE_MINUS_SRC_ALPHA;
	GLint filter = GL_NEAREST;
	GLint useTexture = 0;
	GLint clampUv = 1;
	GLint mixedBlend = 0;
	float uvBounds[4] = {};
};

struct GfxDrawCommand
{
	GLenum mode;
	GLint first;
	GLsizei count;
	GfxDrawState state;
};

static GfxDrawState gDrawState, gAppliedState;
static bool gAppliedStateValid = false;
static bool gAppliedTextureValid = false;
static std::vector<GfxDrawCommand> gDrawCommands;

static void GfxBegin(GLenum vertexMode)
{
	if (gVertexMode != (GLenum)-1) return;
	gVertexMode = vertexMode;
	gPrimitiveStart = gNumVertices;
}

static void SetBlendFunc(GLenum theSrc, GLenum theDst)
{
	gDrawState.blendSrc = theSrc;
	gDrawState.blendDst = theDst;
}

static void SetMixedBlendMode(bool theEnabled)
{
	gDrawState.mixedBlend = theEnabled ? 1 : 0;
}

static void GfxApplyState(const GfxDrawState& state)
{
	if (!gAppliedStateValid || gAppliedState.blendSrc != state.blendSrc || gAppliedState.blendDst != state.blendDst)
		glBlendFunc(state.blendSrc, state.blendDst);
	if (!gAppliedStateValid || gAppliedState.useTexture != state.useTexture)
		glUniform1i(gUfUseTexture, state.useTexture);
	if (!gAppliedStateValid || gAppliedState.mixedBlend != state.mixedBlend)
		glUniform1i(gUfMixedBlend, state.mixedBlend);

	if (state.useTexture)
	{
		bool aTextureChanged = !gAppliedTextureValid || gAppliedState.texture != state.texture;
		if (aTextureChanged)
			glBindTexture(GL_TEXTURE_2D, state.texture);
		if (aTextureChanged || gAppliedState.filter != state.filter)
		{
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, state.filter);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, state.filter);
		}
		if (!gAppliedTextureValid || gAppliedState.clampUv != state.clampUv)
			glUniform1i(gUfClampUvEnabled, state.clampUv);
		if (!gAppliedTextureValid || memcmp(gAppliedState.uvBounds, state.uvBounds, sizeof(state.uvBounds)) != 0)
			glUniform4fv(gUfUvBounds, 1, state.uvBounds);

		gAppliedState.texture = state.texture;
		gAppliedState.filter = state.filter;
		gAppliedState.clampUv = state.clampUv;
		memcpy(gAppliedState.uvBounds, state.uvBounds, sizeof(state.uvBounds));
		gAppliedTextureValid = true;
	}
	gAppliedState.blendSrc = state.blendSrc;
	gAppliedState.blendDst = state.blendDst;
	gAppliedState.useTexture = state.useTexture;
	gAppliedState.mixedBlend = state.mixedBlend;
	gAppliedStateValid = true;
}

static void GfxSubmit()
{
	if (gDrawCommands.empty()) return;

	glBindBuffer(GL_ARRAY_BUFFER, gVbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(GLVertex) * gNumVertices, gVertices.data(), GL_DYNAMIC_DRAW);
	glActiveTexture(GL_TEXTURE0);
	for (const auto& command : gDrawCommands)
	{
		GfxApplyState(command.state);
		glDrawArrays(command.mode, command.first, command.count);
	}
	gDrawCommands.clear();
	gNumVertices = 0;
}

static void GfxEnd()
{
	if (gVertexMode == (GLenum)-1) return;
	if (gNumVertices > gPrimitiveStart)
		gDrawCommands.push_back({gVertexMode, gPrimitiveStart, gNumVertices - gPrimitiveStart, gDrawState});
	gVertexMode = (GLenum)-1;
}

static void GfxFlush()
{
	GfxEnd();
	GfxSubmit();
}

static void GfxEnsureSpace(int theAdditional)
{
	if (gVertexMode == (GLenum)-1 || gNumVertices + theAdditional <= MAX_VERTICES) return;
	GLenum oldMode = gVertexMode;
	GfxEnd();
	GfxSubmit();
	GfxBegin(oldMode);
}

static void GfxAddVertices(const GLVertex *arr, int arrCount)
{
	if (gVertexMode == (GLenum)-1) return;
	if (arrCount <= 0) return;

	GfxEnsureSpace(arrCount);
	if (arrCount > MAX_VERTICES)
		gVertices.resize(arrCount);
	memcpy(gVertices.data() + gNumVertices, arr, sizeof(GLVertex) * arrCount);
	gNumVertices += arrCount;
}

static void GfxAddVertices(VertexList &arr)
{
	GfxAddVertices(arr.mVerts, (int)arr.size());
}

static void GfxAddVertices(const TriVertex arr[][3], int arrCount, unsigned int theColor,
						   float tx, float ty, float aMaxTotalU, float aMaxTotalV, const uint8_t* theDrawModes = nullptr)
{
	if (gVertexMode == (GLenum)-1) return;
	if (arrCount <= 0) return;

	GfxEnsureSpace(arrCount * 3);
	if (arrCount * 3 > MAX_VERTICES)
		gVertices.resize(arrCount * 3);

	GLVertex* dst = gVertices.data() + gNumVertices;
	for (int tri = 0; tri < arrCount; tri++)
	{
		const TriVertex* v = arr[tri];
		for (int i = 0; i < 3; i++)
		{
			dst[i].sx    = v[i].x + tx;
			dst[i].sy    = v[i].y + ty;
			dst[i].sz    = theDrawModes != nullptr && theDrawModes[tri] == Graphics::DRAWMODE_ADDITIVE ? 1.0f : 0.0f;
			dst[i].color = GetColorFromTriVertex(v[i], theColor);
			dst[i].tu    = v[i].u * aMaxTotalU;
			dst[i].tv    = v[i].v * aMaxTotalV;
		}
		dst += 3;
		gNumVertices += 3;
	}
}

// Unified GLSL body; VERT_IN / V2F / FRAG_OUT / TEX2D macros from GLPlatform.h.
static constexpr const char *SHADER_CODE = R"DELIMITER(
V2F vec4 v_color;
V2F vec2 v_uv;
V2F float v_additive;

#ifdef VERTEX
	uniform mat4 u_viewProj;
	VERT_IN vec3 a_position;
	VERT_IN vec4 a_color;
	VERT_IN vec2 a_uv;
	void main() {
		v_color = a_color;
		v_uv = a_uv;
		v_additive = a_position.z;
		gl_Position = u_viewProj * vec4(a_position.xy, 0.0, 1.0);
	}
#endif
#ifdef FRAGMENT
	uniform sampler2D u_texture;
	uniform int u_useTexture;
	uniform vec4 u_uvBounds;
	uniform int u_clampUvEnabled;
	uniform int u_mixedBlend;
	void main() {
		vec4 fragColor = v_color;
		if (u_useTexture != 0) {
			vec2 uv = (u_clampUvEnabled != 0) ? clamp(v_uv, u_uvBounds.xy, u_uvBounds.zw) : v_uv;
			fragColor = TEX2D(u_texture, uv) * v_color;
		}
		if (u_mixedBlend != 0) {
			// Premultiplied normal uses the source alpha; additive clears it to keep the destination.
			fragColor.rgb *= fragColor.a;
			if (v_additive != 0.0)
				fragColor.a = 0.0;
		}
		FRAG_OUT = fragColor;
	}
#endif
)DELIMITER";

static GLuint shaderCompile(const char *src, size_t srcLen, GLenum type)
{
	// GLSL ES 1.00 for native ES contexts; GLSL 1.20 for desktop GL fallback.
	const char *versionLine = gDesktopGLFallback
		? "#version 120\n"
		: "#version 100\nprecision mediump float;\n";
	const char *macros = (type == GL_VERTEX_SHADER)
		? GLSL_VERT_MACROS "#define VERTEX\n"
		: GLSL_FRAG_MACROS "#define FRAGMENT\n";

	const GLchar *strings[3]  = { versionLine, macros, src };
	GLint         lengths[3]  = { static_cast<GLint>(strlen(versionLine)), static_cast<GLint>(strlen(macros)), static_cast<GLint>(srcLen) };

	GLuint shader = glCreateShader(type);
	glShaderSource(shader, 3, strings, lengths);
	glCompileShader(shader);

	GLint ok;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
	if (!ok)
	{
		GLint logLen;
		glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLen);
		char *log = (char*)malloc(logLen);
		glGetShaderInfoLog(shader, logLen, &logLen, log);
		Sexy::LogInfoLn("Shader error: {}\n{}{}{}", log, strings[0], strings[1], strings[2]);
		free(log);
		glDeleteShader(shader);
		if (gSexyAppBase != nullptr)
			gSexyAppBase->Shutdown();
		else
			exit(1);
		return 0;
	}
	return shader;
}

static GLuint shaderLoad(const char *src)
{
	GLuint vert = shaderCompile(src, strlen(src), GL_VERTEX_SHADER);
	GLuint frag = shaderCompile(src, strlen(src), GL_FRAGMENT_SHADER);
	if (vert == 0 || frag == 0)
	{
		if (vert != 0)
			glDeleteShader(vert);
		if (frag != 0)
			glDeleteShader(frag);
		return 0;
	}

	GLuint prog = glCreateProgram();
	glAttachShader(prog, vert);
	glAttachShader(prog, frag);

	const char *attribs[] = { "a_position", "a_color", "a_uv" };
	for (int i = 0; i < 3; i++)
		glBindAttribLocation(prog, i, attribs[i]);

	glLinkProgram(prog);
	glDeleteShader(vert);
	glDeleteShader(frag);
	return prog;
}

// Non-fatal shader compiler for optional post-process passes (safe fallback on any driver error)
static GLuint shaderCompileOptional(const char *src, size_t srcLen, GLenum type)
{
	const char *versionLine = gDesktopGLFallback
		? "#version 120\n"
		: "#version 100\nprecision mediump float;\n";
	const char *macros = (type == GL_VERTEX_SHADER)
		? GLSL_VERT_MACROS "#define VERTEX\n"
		: GLSL_FRAG_MACROS "#define FRAGMENT\n";

	const GLchar *strings[3] = { versionLine, macros, src };
	GLint lengths[3] = {
		static_cast<GLint>(strlen(versionLine)),
		static_cast<GLint>(strlen(macros)),
		static_cast<GLint>(srcLen)
	};

	GLuint shader = glCreateShader(type);
	if (shader == 0)
		return 0;

	glShaderSource(shader, 3, strings, lengths);
	glCompileShader(shader);

	GLint ok = 0;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
	if (!ok)
	{
		GLint logLen = 0;
		glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLen);
		if (logLen > 1)
		{
			std::vector<char> log(static_cast<size_t>(logLen));
			glGetShaderInfoLog(shader, logLen, &logLen, log.data());
			Sexy::LogErrorLn("Optional post-process shader compile failed: {}", log.data());
		}
		glDeleteShader(shader);
		return 0;
	}
	return shader;
}

static GLuint shaderLoadOptional(const char *src)
{
	GLuint vert = shaderCompileOptional(src, strlen(src), GL_VERTEX_SHADER);
	GLuint frag = shaderCompileOptional(src, strlen(src), GL_FRAGMENT_SHADER);
	if (vert == 0 || frag == 0)
	{
		if (vert != 0)
			glDeleteShader(vert);
		if (frag != 0)
			glDeleteShader(frag);
		return 0;
	}

	GLuint prog = glCreateProgram();
	if (prog == 0)
	{
		glDeleteShader(vert);
		glDeleteShader(frag);
		return 0;
	}

	glAttachShader(prog, vert);
	glAttachShader(prog, frag);
	glBindAttribLocation(prog, 0, "a_pos");
	glBindAttribLocation(prog, 1, "a_uv");
	glLinkProgram(prog);
	glDeleteShader(vert);
	glDeleteShader(frag);

	GLint linked = 0;
	glGetProgramiv(prog, GL_LINK_STATUS, &linked);
	if (!linked)
	{
		GLint logLen = 0;
		glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &logLen);
		if (logLen > 1)
		{
			std::vector<char> log(static_cast<size_t>(logLen));
			glGetProgramInfoLog(prog, logLen, &logLen, log.data());
			Sexy::LogErrorLn("Optional post-process shader link failed: {}", log.data());
		}
		glDeleteProgram(prog);
		return 0;
	}
	return prog;
}

// Ultra-minimal passthrough fallback shader (strictly GLSL ES 1.00 / GLSL 1.20)
static constexpr const char *PRESENT_FALLBACK_SHADER_CODE = R"DELIMITER(
V2F vec2 v_uv;

#ifdef VERTEX
	uniform vec4 u_uvRect;
	VERT_IN vec2 a_pos;
	VERT_IN vec2 a_uv;
	void main() {
		v_uv = mix(u_uvRect.xy, u_uvRect.zw, a_uv);
		gl_Position = vec4(a_pos, 0.0, 1.0);
	}
#endif
#ifdef FRAGMENT
	uniform sampler2D u_texture;
	uniform float u_brightness;
	void main() {
		vec3 col = TEX2D(u_texture, clamp(v_uv, vec2(0.0), vec2(1.0))).rgb;
		FRAG_OUT = vec4(col * u_brightness, 1.0);
	}
#endif
)DELIMITER";

// Main Retina output shader with lightweight CAS-style contrast-adaptive sharpening
static constexpr const char *PRESENT_CAS_SHADER_CODE = R"DELIMITER(
V2F vec2 v_uv;

#ifdef VERTEX
	VERT_IN vec2 a_pos;
	VERT_IN vec2 a_uv;
	void main() {
		v_uv = a_uv;
		gl_Position = vec4(a_pos, 0.0, 1.0);
	}
#endif
#ifdef FRAGMENT
	uniform sampler2D u_texture;
	uniform vec2 u_texelSize;
	uniform float u_sharpenStrength;
	uniform float u_edgeFeather;

	void main() {
		vec2 uv = clamp(v_uv, vec2(0.0), vec2(1.0));
		vec3 col = TEX2D(u_texture, uv).rgb;

		if (u_sharpenStrength > 0.001) {
			vec2 dx = vec2(u_texelSize.x, 0.0);
			vec2 dy = vec2(0.0, u_texelSize.y);

			vec3 n = TEX2D(u_texture, clamp(uv - dy, vec2(0.0), vec2(1.0))).rgb;
			vec3 s = TEX2D(u_texture, clamp(uv + dy, vec2(0.0), vec2(1.0))).rgb;
			vec3 w = TEX2D(u_texture, clamp(uv - dx, vec2(0.0), vec2(1.0))).rgb;
			vec3 e = TEX2D(u_texture, clamp(uv + dx, vec2(0.0), vec2(1.0))).rgb;

			vec3 minRgb = min(col, min(min(n, s), min(w, e)));
			vec3 maxRgb = max(col, max(max(n, s), max(w, e)));

			vec3 amp = clamp(min(minRgb, vec3(1.0) - maxRgb) / max(maxRgb, vec3(0.0001)), 0.0, 1.0);
			amp = sqrt(amp);

			vec3 weight = amp * (-0.125 * u_sharpenStrength);
			vec3 rcpWeight = vec3(1.0) / (vec3(1.0) + 4.0 * weight);
			col = clamp(((n + s + w + e) * weight + col) * rcpWeight, 0.0, 1.0);
		}

		if (u_edgeFeather > 0.5) {
			float edgeDist = min(uv.x, 1.0 - uv.x);
			float borderShade = mix(0.88, 1.0, smoothstep(0.0, u_texelSize.x * 4.0, edgeDist));
			col *= borderShade;
		}

		FRAG_OUT = vec4(col, 1.0);
	}
#endif
)DELIMITER";

// 2-pass separable 9-tap Gaussian blur + Aspect-Fill + dimming + vignette + soft frame drop shadow
static constexpr const char *AMBIENT_BLUR_SHADER_CODE = R"DELIMITER(
V2F vec2 v_uv;
V2F vec2 v_screenUv;

#ifdef VERTEX
	uniform vec4 u_uvRect;
	VERT_IN vec2 a_pos;
	VERT_IN vec2 a_uv;
	void main() {
		v_screenUv = a_uv;
		v_uv = mix(u_uvRect.xy, u_uvRect.zw, a_uv);
		gl_Position = vec4(a_pos, 0.0, 1.0);
	}
#endif
#ifdef FRAGMENT
	uniform sampler2D u_texture;
	uniform vec2 u_blurDir;
	uniform int u_applyGrading;
	uniform float u_brightness;
	uniform vec4 u_mainRectUv;

	vec3 sampleSafe(vec2 uv) {
		return TEX2D(u_texture, clamp(uv, vec2(0.002), vec2(0.998))).rgb;
	}

	void main() {
		vec3 col = sampleSafe(v_uv) * 0.2270270;
		col += (sampleSafe(v_uv + u_blurDir * 1.0) + sampleSafe(v_uv - u_blurDir * 1.0)) * 0.1945946;
		col += (sampleSafe(v_uv + u_blurDir * 2.0) + sampleSafe(v_uv - u_blurDir * 2.0)) * 0.1216216;
		col += (sampleSafe(v_uv + u_blurDir * 3.0) + sampleSafe(v_uv - u_blurDir * 3.0)) * 0.0540541;
		col += (sampleSafe(v_uv + u_blurDir * 4.0) + sampleSafe(v_uv - u_blurDir * 4.0)) * 0.0162162;

		if (u_applyGrading != 0) {
			vec2 centered = (v_screenUv - vec2(0.5)) * 2.0;
			float vignette = clamp(1.0 - dot(centered, centered) * 0.22, 0.56, 1.0);
			col *= (u_brightness * vignette);

			// Soft outer drop-shadow around the centered 800x600 main frame
			float dLeft = max(0.0, u_mainRectUv.x - v_screenUv.x);
			float dRight = max(0.0, v_screenUv.x - u_mainRectUv.z);
			float dBot = max(0.0, u_mainRectUv.y - v_screenUv.y);
			float dTop = max(0.0, v_screenUv.y - u_mainRectUv.w);
			float edgeDist = max(max(dLeft, dRight), max(dBot, dTop));
			float shadow = mix(0.56, 1.0, smoothstep(0.0, 0.028, edgeDist));
			col *= shadow;
		}

		FRAG_OUT = vec4(col, 1.0);
	}
#endif
)DELIMITER";

// Orthographic projection
static void MakeOrthoMatrix(float l, float r, float b, float t, float n, float f, float* m)
{
	m[0]  = 2.0f / (r - l);  m[1]  = 0;                m[2]  = 0;                 m[3]  = 0;
	m[4]  = 0;                m[5]  = 2.0f / (t - b);   m[6]  = 0;                 m[7]  = 0;
	m[8]  = 0;                m[9]  = 0;                 m[10] = -2.0f / (f - n);   m[11] = 0;
	m[12] = -(r+l)/(r-l);    m[13] = -(t+b)/(t-b);     m[14] = -(f+n)/(f-n);      m[15] = 1;
}

static void CopyImageToTexture8888(MemoryImage *img, int offx, int offy,
	int w, int h, int pitch, int dstH, bool padR, bool padB, bool create)
{
	std::vector<uint32_t> aDst(pitch * dstH);
	uint32_t *dst = aDst.data();

	if (img->mColorTable == nullptr)
	{
		uint32_t *srcRow = (uint32_t*)img->GetBits() + offy * img->GetWidth() + offx;
		uint32_t *dstRow = dst;
		for (int y = 0; y < h; y++)
		{
			uint32_t *s = srcRow, *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = ArgbToRgba(*s++);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}
	else
	{
		uint8_t  *srcRow = (uint8_t*)img->mColorIndices.get() + offy * img->GetWidth() + offx;
		uint32_t *dstRow = dst;
		uint32_t *pal = (uint32_t*)img->mColorTable.get();
		for (int y = 0; y < h; y++)
		{
			uint8_t *s = srcRow; uint32_t *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = ArgbToRgba(pal[*s++]);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}

	if (padB)
	{
		uint32_t *lastRow = dst + pitch * (h - 1);
		for (int y = h; y < dstH; y++)
			memcpy(dst + pitch * y, lastRow, pitch * sizeof(uint32_t));
	}

	if (create)
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pitch, dstH, 0, GL_RGBA, GL_UNSIGNED_BYTE, dst);
	else
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pitch, dstH, GL_RGBA, GL_UNSIGNED_BYTE, dst);
}

static void CopyImageToTexture4444(MemoryImage *img, int offx, int offy,
	int w, int h, int pitch, int dstH, bool padR, bool padB, bool create)
{
	std::vector<uint16_t> aDst(pitch * dstH);
	uint16_t *dst = aDst.data();

	auto argbTo4444 = [](uint32_t p) -> uint16_t {
		return static_cast<uint16_t>(
			((p >> 8)  & 0xF000) | ((p >> 4) & 0x0F00) |
			 (p        & 0x00F0) | ((p >> 28) & 0x000F));
	};

	if (img->mColorTable == nullptr)
	{
		uint32_t *srcRow = (uint32_t*)img->GetBits() + offy * img->GetWidth() + offx;
		uint16_t *dstRow = dst;
		for (int y = 0; y < h; y++)
		{
			uint32_t *s = srcRow; uint16_t *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = argbTo4444(*s++);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}
	else
	{
		uint8_t  *srcRow = (uint8_t*)img->mColorIndices.get() + offy * img->GetWidth() + offx;
		uint16_t *dstRow = dst;
		uint32_t *pal = (uint32_t*)img->mColorTable.get();
		for (int y = 0; y < h; y++)
		{
			uint8_t *s = srcRow; uint16_t *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = argbTo4444(pal[*s++]);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}

	if (padB)
	{
		uint16_t *lastRow = dst + pitch * (h - 1);
		for (int y = h; y < dstH; y++)
			memcpy(dst + pitch * y, lastRow, pitch * sizeof(uint16_t));
	}

	if (create)
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pitch, dstH, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, dst);
	else
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pitch, dstH, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, dst);
}

static void CopyImageToTexture565(MemoryImage *img, int offx, int offy,
	int w, int h, int pitch, int dstH, bool padR, bool padB, bool create)
{
	std::vector<uint16_t> aDst(pitch * dstH);
	uint16_t *dst = aDst.data();

	auto argbTo565 = [](uint32_t p) -> uint16_t {
		return static_cast<uint16_t>(
			((p >> 8) & 0xF800) | ((p >> 5) & 0x07E0) | ((p >> 3) & 0x001F));
	};

	if (img->mColorTable == nullptr)
	{
		uint32_t *srcRow = (uint32_t*)img->GetBits() + offy * img->GetWidth() + offx;
		uint16_t *dstRow = dst;
		for (int y = 0; y < h; y++)
		{
			uint32_t *s = srcRow; uint16_t *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = argbTo565(*s++);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}
	else
	{
		uint8_t  *srcRow = (uint8_t*)img->mColorIndices.get() + offy * img->GetWidth() + offx;
		uint16_t *dstRow = dst;
		uint32_t *pal = (uint32_t*)img->mColorTable.get();
		for (int y = 0; y < h; y++)
		{
			uint8_t *s = srcRow; uint16_t *d = dstRow;
			for (int x = 0; x < w; x++)
				*d++ = argbTo565(pal[*s++]);
			if (padR) *d = *(d - 1);
			srcRow += img->GetWidth();
			dstRow += pitch;
		}
	}

	if (padB)
	{
		uint16_t *lastRow = dst + pitch * (h - 1);
		for (int y = h; y < dstH; y++)
			memcpy(dst + pitch * y, lastRow, pitch * sizeof(uint16_t));
	}

	if (create)
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, pitch, dstH, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, dst);
	else
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pitch, dstH, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, dst);
}

static void CopyImageToTexturePalette8(MemoryImage *img, int offx, int offy,
	int w, int h, int pitch, int dstH, bool padR, bool padB, bool create)
{
	std::vector<uint32_t> aDst(pitch * dstH);
	uint32_t *dst = aDst.data();
	uint8_t  *srcRow = (uint8_t*)img->mColorIndices.get() + offy * img->GetWidth() + offx;
	uint32_t *dstRow = dst;
	uint32_t *pal = (uint32_t*)img->mColorTable.get();

	for (int y = 0; y < h; y++)
	{
		uint8_t *s = srcRow; uint32_t *d = dstRow;
		for (int x = 0; x < w; x++)
			*d++ = ArgbToRgba(pal[*s++]);
		if (padR) *d = *(d - 1);
		srcRow += img->GetWidth();
		dstRow += pitch;
	}

	if (padB)
	{
		uint32_t *lastRow = dst + pitch * (h - 1);
		for (int y = h; y < dstH; y++)
			memcpy(dst + pitch * y, lastRow, pitch * sizeof(uint32_t));
	}

	if (create)
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pitch, dstH, 0, GL_RGBA, GL_UNSIGNED_BYTE, dst);
	else
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pitch, dstH, GL_RGBA, GL_UNSIGNED_BYTE, dst);
}

static void CopyImageToTexture(MemoryImage *img, int offx, int offy,
	int texW, int texH, PixelFormat fmt, bool create)
{
	GLint wrap = (img->mRenderFlags & RenderImageFlag_Repeat) ? GL_REPEAT : GL_CLAMP_TO_EDGE;
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);

	int w = std::min(texW, img->GetWidth()  - offx);
	int h = std::min(texH, img->GetHeight() - offy);
	bool padR = w < texW, padB = h < texH;

	if (w > 0 && h > 0)
	{
		switch (fmt)
		{
		case PixelFormat_A8R8G8B8: CopyImageToTexture8888    (img, offx, offy, w, h, texW, texH, padR, padB, create); break;
		case PixelFormat_A4R4G4B4: CopyImageToTexture4444    (img, offx, offy, w, h, texW, texH, padR, padB, create); break;
		case PixelFormat_R5G6B5:   CopyImageToTexture565     (img, offx, offy, w, h, texW, texH, padR, padB, create); break;
		case PixelFormat_Palette8: CopyImageToTexturePalette8(img, offx, offy, w, h, texW, texH, padR, padB, create); break;
		case PixelFormat_Unknown:  break;
		}
	}
}

static int GetClosestPowerOf2Above(int n)
{
	int p = 1;
	while (p < n) p <<= 1;
	return p;
}

static bool IsPowerOf2(int n)
{
	return n > 0 && (n & (n - 1)) == 0;
}

static void GetBestTextureDimensions(int &w, int &h, bool isEdge, bool usePow2, uint32_t flags)
{
	if (flags & RenderImageFlag_Use64By64Subdivisions) { w = h = 64; return; }

	static int* sGoodSizes = nullptr;
	if (!sGoodSizes)
	{
		sGoodSizes = new int[MAX_TEXTURE_SIZE];
		int pow2 = 1;
		for (int i = 0; i < MAX_TEXTURE_SIZE; i++)
		{
			if (i > pow2) pow2 <<= 1;
			int good = pow2;
			if (good - i > 64)
			{
				good >>= 1;
				while (true)
				{
					int leftover = i % good;
					if (leftover < 64 || IsPowerOf2(leftover)) break;
					good >>= 1;
				}
			}
			sGoodSizes[i] = good;
		}
	}

	int aw = w, ah = h;
	if (usePow2)
	{
		if (isEdge || (flags & RenderImageFlag_MinimizeNumSubdivisions))
		{
			aw = aw >= gMaxTextureWidth  ? gMaxTextureWidth  : GetClosestPowerOf2Above(aw);
			ah = ah >= gMaxTextureHeight ? gMaxTextureHeight : GetClosestPowerOf2Above(ah);
		}
		else
		{
			aw = aw >= gMaxTextureWidth  ? gMaxTextureWidth  : sGoodSizes[aw];
			ah = ah >= gMaxTextureHeight ? gMaxTextureHeight : sGoodSizes[ah];
		}
	}
	aw = std::max(aw, gMinTextureWidth);
	ah = std::max(ah, gMinTextureHeight);
	w = aw; h = ah;
}

TextureData::TextureData()
	: mWidth(0), mHeight(0), mTexVecWidth(0), mTexVecHeight(0),
	  mBitsChangedCount(0), mTexMemSize(0), mTexPieceWidth(64), mTexPieceHeight(64),
	  mPixelFormat(PixelFormat_Unknown), mImageFlags(0)
{
}

TextureData::~TextureData()
{
	ReleaseTextures();
}

void TextureData::ReleaseTextures()
{
	GfxFlush();
	gAppliedTextureValid = false;
	for (auto &piece : mTextures)
		glDeleteTextures(1, &piece.mTexture);
	mTextures.clear();
	mTexMemSize = 0;
}

void TextureData::CreateTextureDimensions(MemoryImage *theImage)
{
	int aWidth  = theImage->GetWidth();
	int aHeight = theImage->GetHeight();

	mTexPieceWidth  = aWidth;
	mTexPieceHeight = aHeight;
	GetBestTextureDimensions(mTexPieceWidth, mTexPieceHeight, false, true, mImageFlags);

	int aRightWidth  = aWidth % mTexPieceWidth;
	int aRightHeight = mTexPieceHeight;
	if (aRightWidth > 0)
		GetBestTextureDimensions(aRightWidth, aRightHeight, true, true, mImageFlags);
	else
		aRightWidth = mTexPieceWidth;

	int aBottomWidth  = mTexPieceWidth;
	int aBottomHeight = aHeight % mTexPieceHeight;
	if (aBottomHeight > 0)
		GetBestTextureDimensions(aBottomWidth, aBottomHeight, true, true, mImageFlags);
	else
		aBottomHeight = mTexPieceHeight;

	int aCornerWidth  = aRightWidth;
	int aCornerHeight = aBottomHeight;
	GetBestTextureDimensions(aCornerWidth, aCornerHeight, true, true, mImageFlags);

	mTexVecWidth  = (aWidth  + mTexPieceWidth  - 1) / mTexPieceWidth;
	mTexVecHeight = (aHeight + mTexPieceHeight - 1) / mTexPieceHeight;
	mTextures.resize(mTexVecWidth * mTexVecHeight);

	for (auto &p : mTextures)        { p.mTexture = 0; p.mWidth = mTexPieceWidth; p.mHeight = mTexPieceHeight; }
	for (unsigned i = mTexVecWidth - 1; i < mTextures.size(); i += mTexVecWidth)
									  { mTextures[i].mWidth = aRightWidth;  mTextures[i].mHeight = aRightHeight; }
	for (unsigned i = mTexVecWidth * (mTexVecHeight - 1); i < mTextures.size(); i++)
									  { mTextures[i].mWidth = aBottomWidth; mTextures[i].mHeight = aBottomHeight; }
	mTextures.back().mWidth  = aCornerWidth;
	mTextures.back().mHeight = aCornerHeight;

	mMaxTotalU = aWidth  / (float)mTexPieceWidth;
	mMaxTotalV = aHeight / (float)mTexPieceHeight;
}

void TextureData::CreateTextures(MemoryImage *theImage)
{
	GfxFlush();
	theImage->DeleteSWBuffers();

	PixelFormat aFormat = PixelFormat_A8R8G8B8;
	theImage->CommitBits();

#if !PVZP_TARGET_IOS
	if (!theImage->mHasAlpha && !theImage->mHasTrans
		&& (gSupportedPixelFormats & PixelFormat_R5G6B5)
		&& !(theImage->mRenderFlags & RenderImageFlag_UseA8R8G8B8))
		aFormat = PixelFormat_R5G6B5;

	if ((theImage->mRenderFlags & RenderImageFlag_UseA4R4G4B4)
		&& aFormat == PixelFormat_A8R8G8B8
		&& (gSupportedPixelFormats & PixelFormat_A4R4G4B4))
		aFormat = PixelFormat_A4R4G4B4;
#endif

	if (aFormat == PixelFormat_A8R8G8B8 && !(gSupportedPixelFormats & PixelFormat_A8R8G8B8))
		aFormat = PixelFormat_A4R4G4B4;

	bool createTextures = false;
	if (mWidth != theImage->mWidth || mHeight != theImage->mHeight
		|| aFormat != mPixelFormat
		|| (theImage->mRenderFlags & RenderImageFlag_TextureMask) != mImageFlags)
	{
		ReleaseTextures();
		mPixelFormat = aFormat;
		mImageFlags  = theImage->mRenderFlags & RenderImageFlag_TextureMask;
		CreateTextureDimensions(theImage);
		createTextures = true;
	}

	int aHeight = theImage->GetHeight();
	int aWidth  = theImage->GetWidth();
	int fmtSize = (aFormat == PixelFormat_R5G6B5 || aFormat == PixelFormat_A4R4G4B4) ? 2 : 4;

	int idx = 0;
	for (int y = 0; y < aHeight; y += mTexPieceHeight)
	{
		for (int x = 0; x < aWidth; x += mTexPieceWidth, idx++)
		{
			TextureDataPiece &piece = mTextures[idx];
			if (createTextures)
			{
				glGenTextures(1, &piece.mTexture);
				mTexMemSize += piece.mWidth * piece.mHeight * fmtSize;
			}
			glBindTexture(GL_TEXTURE_2D, piece.mTexture);
			CopyImageToTexture(theImage, x, y, piece.mWidth, piece.mHeight, aFormat, createTextures);
		}
	}

	mWidth  = theImage->mWidth;
	mHeight = theImage->mHeight;
	mBitsChangedCount = theImage->mBitsChangedCount;
	mPixelFormat = aFormat;
	gAppliedTextureValid = false;
}

void TextureData::CheckCreateTextures(MemoryImage *theImage)
{
	if (mPixelFormat == PixelFormat_Unknown
		|| theImage->mWidth != mWidth || theImage->mHeight != mHeight
		|| theImage->mBitsChangedCount != mBitsChangedCount
		|| (theImage->mRenderFlags & RenderImageFlag_TextureMask) != mImageFlags)
	{
		CreateTextures(theImage);
		if (theImage->mPurgeBits)
			theImage->PurgeBits();
	}
	else if (theImage->mPurgeBits && theImage->mBits != nullptr)
		theImage->PurgeBits();
}

GLuint& TextureData::GetTexture(int x, int y, int &width, int &height,
								float &u1, float &v1, float &u2, float &v2,
								float *uvBounds)
{
	int tx = x / mTexPieceWidth, ty = y / mTexPieceHeight;
	TextureDataPiece &p = mTextures[ty * mTexVecWidth + tx];

	int left = x % mTexPieceWidth, top = y % mTexPieceHeight;
	int right  = std::min(left + width,  p.mWidth);
	int bottom = std::min(top  + height, p.mHeight);
	width  = right - left;
	height = bottom - top;

	u1 = (float)left  / p.mWidth;  v1 = (float)top    / p.mHeight;
	u2 = (float)right / p.mWidth;  v2 = (float)bottom / p.mHeight;

	// Half-texel inset for shader UV clamping; midpoint fallback guarantees min <= max.
	float halfU = 0.5f / p.mWidth, halfV = 0.5f / p.mHeight;
	float midU = (u1 + u2) * 0.5f, midV = (v1 + v2) * 0.5f;
	uvBounds[0] = std::min(u1 + halfU, midU);  uvBounds[1] = std::min(v1 + halfV, midV);
	uvBounds[2] = std::max(u2 - halfU, midU);  uvBounds[3] = std::max(v2 - halfV, midV);
	return p.mTexture;
}

GLuint& TextureData::GetTextureF(float x, float y, float &width, float &height,
								 float &u1, float &v1, float &u2, float &v2,
								 float *uvBounds)
{
	int tx = (int)(x / mTexPieceWidth), ty = (int)(y / mTexPieceHeight);
	TextureDataPiece &p = mTextures[ty * mTexVecWidth + tx];

	float left   = x - tx * mTexPieceWidth;
	float top    = y - ty * mTexPieceHeight;
	float right  = std::min(left + width,  (float)p.mWidth);
	float bottom = std::min(top  + height, (float)p.mHeight);
	width  = right - left;
	height = bottom - top;

	u1 = left   / p.mWidth;  v1 = top    / p.mHeight;
	u2 = right  / p.mWidth;  v2 = bottom / p.mHeight;

	float halfU = 0.5f / p.mWidth, halfV = 0.5f / p.mHeight;
	float midU = (u1 + u2) * 0.5f, midV = (v1 + v2) * 0.5f;
	uvBounds[0] = std::min(u1 + halfU, midU);  uvBounds[1] = std::min(v1 + halfV, midV);
	uvBounds[2] = std::max(u2 - halfU, midU);  uvBounds[3] = std::max(v2 - halfV, midV);
	return p.mTexture;
}

static void SetLinearFilter(bool linear)
{
	gLinearFilter = linear;
}

static constexpr float kDefaultUvBounds[4] = { 0.f, 0.f, 1.f, 1.f };

static void GfxBindTexture(GLuint tex, const float *uvBounds = kDefaultUvBounds, bool clampUv = true)
{
	gDrawState.texture = tex;
#if PVZP_TARGET_IOS
	gDrawState.filter = GL_LINEAR;
#else
	gDrawState.filter = gLinearFilter ? GL_LINEAR : GL_NEAREST;
#endif
	gDrawState.clampUv = clampUv ? 1 : 0;
	memcpy(gDrawState.uvBounds, uvBounds, sizeof(gDrawState.uvBounds));
}

void TextureData::Blt(float theX, float theY, const Rect& theSrcRect, const Color& theColor)
{
	int srcLeft   = theSrcRect.mX;
	int srcTop    = theSrcRect.mY;
	int srcRight  = srcLeft + theSrcRect.mWidth;
	int srcBottom = srcTop  + theSrcRect.mHeight;
	if (srcLeft >= srcRight || srcTop >= srcBottom) return;

	uint32_t aColor = theColor.ToGLColor();
	glActiveTexture(GL_TEXTURE0);
	gDrawState.useTexture = 1;

	int srcX, srcY;
	float dstX, dstY;
	int w, h;
	float u1, v1, u2, v2;
	float uvb[4];

	srcY = srcTop; dstY = theY;
	while (srcY < srcBottom)
	{
		srcX = srcLeft; dstX = theX;
		while (srcX < srcRight)
		{
			w = srcRight - srcX; h = srcBottom - srcY;
			GLuint &tex = GetTexture(srcX, srcY, w, h, u1, v1, u2, v2, uvb);
			float x = dstX, y = dstY;

			GLVertex v[4] = {
				{ x,     y,     0, aColor, u1, v1 },
				{ x,     y + h, 0, aColor, u1, v2 },
				{ x + w, y,     0, aColor, u2, v1 },
				{ x + w, y + h, 0, aColor, u2, v2 },
			};
			GfxBindTexture(tex, uvb);
			GfxBegin(GL_TRIANGLE_STRIP);
			GfxAddVertices(v, 4);
			GfxEnd();

			srcX += w; dstX += w;
		}
		srcY += h; dstY += h;
	}
}

static inline float GetCoord(const GLVertex& v, int n)
{
	switch (n)
	{
	case 0: return v.sx; case 1: return v.sy; case 2: return v.sz;
	case 3: return v.tu; case 4: return v.tv; default: return 0;
	}
}

static inline GLVertex Interpolate(const GLVertex &a, const GLVertex &b, float t)
{
	GLVertex r = a;
	r.sx = a.sx + t * (b.sx - a.sx);
	r.sy = a.sy + t * (b.sy - a.sy);
	r.tu = a.tu + t * (b.tu - a.tu);
	r.tv = a.tv + t * (b.tv - a.tv);
	if (a.color != b.color)
	{
		auto lerp = [&](int shift) {
			return (int)(((a.color >> shift) & 0xff) + t * (((b.color >> shift) & 0xff) - ((a.color >> shift) & 0xff)));
		};
		r.color = (lerp(0)) | (lerp(8) << 8) | (lerp(16) << 16) | (lerp(24) << 24);
	}
	return r;
}

template<class Pred>
struct PointClipper
{
	Pred mPred;

	void ClipPoint(int n, float clipVal, const GLVertex& v1, const GLVertex& v2, VertexList& out)
	{
		bool c1 = mPred(GetCoord(v1, n), clipVal);
		bool c2 = mPred(GetCoord(v2, n), clipVal);
		if (!c1)
		{
			if (!c2)
				out.push_back(v2);
			else
				out.push_back(Interpolate(v1, v2, (clipVal - GetCoord(v1, n)) / (GetCoord(v2, n) - GetCoord(v1, n))));
		}
		else if (!c2)
		{
			out.push_back(Interpolate(v1, v2, (clipVal - GetCoord(v1, n)) / (GetCoord(v2, n) - GetCoord(v1, n))));
			out.push_back(v2);
		}
	}

	void ClipPoints(int n, float clipVal, VertexList& in, VertexList& out)
	{
		if (in.size() < 2) return;
		ClipPoint(n, clipVal, in[in.size() - 1], in[0], out);
		for (int i = 0; i < in.size() - 1; i++)
			ClipPoint(n, clipVal, in[i], in[i + 1], out);
	}
};

static void DrawPolyClipped(const Rect *clip, const VertexList &list)
{
	VertexList l1, l2;
	l1 = list;

	int left = clip->mX, top = clip->mY;
	int right = left + clip->mWidth, bottom = top + clip->mHeight;

	VertexList *in = &l1, *out = &l2;
	PointClipper<std::less<float>>          lc;
	PointClipper<std::greater_equal<float>> gc;

	lc.ClipPoints(0, left,   *in, *out); std::swap(in, out); out->clear();
	lc.ClipPoints(1, top,    *in, *out); std::swap(in, out); out->clear();
	gc.ClipPoints(0, right,  *in, *out); std::swap(in, out); out->clear();
	gc.ClipPoints(1, bottom, *in, *out);

	if (out->size() >= 3)
	{
		GfxBegin(GL_TRIANGLE_FAN);
		GfxAddVertices(*out);
		GfxEnd();
	}
}

static void DoPolyTextureClip(VertexList &list)
{
	VertexList l2;
	VertexList *in = &list, *out = &l2;
	PointClipper<std::less<float>>          lc;
	PointClipper<std::greater_equal<float>> gc;

	lc.ClipPoints(3, 0, *in, *out); std::swap(in, out); out->clear();
	lc.ClipPoints(4, 0, *in, *out); std::swap(in, out); out->clear();
	gc.ClipPoints(3, 1, *in, *out); std::swap(in, out); out->clear();
	gc.ClipPoints(4, 1, *in, *out);
}

void TextureData::BltTransformed(const SexyMatrix3 &theTrans, const Rect& theSrcRect,
	const Color& theColor, const Rect *theClipRect, float theX, float theY, bool center)
{
	int srcLeft   = theSrcRect.mX;
	int srcTop    = theSrcRect.mY;
	int srcRight  = srcLeft + theSrcRect.mWidth;
	int srcBottom = srcTop  + theSrcRect.mHeight;
	if (srcLeft >= srcRight || srcTop >= srcBottom) return;

	float startx = 0, starty = 0;
	if (center)
	{
		startx = -theSrcRect.mWidth  / 2.0f;
		starty = -theSrcRect.mHeight / 2.0f;
	}

	uint32_t aColor = theColor.ToGLColor();
	glActiveTexture(GL_TEXTURE0);
	gDrawState.useTexture = 1;

	int srcX, srcY;
	float dstX, dstY;
	int w, h;
	float u1, v1, u2, v2;
	float uvb[4];

	srcY = srcTop; dstY = starty;
	while (srcY < srcBottom)
	{
		srcX = srcLeft; dstX = startx;
		while (srcX < srcRight)
		{
			w = srcRight - srcX; h = srcBottom - srcY;
			GLuint &tex = GetTexture(srcX, srcY, w, h, u1, v1, u2, v2, uvb);

			float x = dstX, y = dstY;
			SexyVector2 p[4] = { {x, y}, {x, y+h}, {x+w, y}, {x+w, y+h} };
			SexyVector2 tp[4];
			for (int i = 0; i < 4; i++)
			{
				tp[i] = theTrans * p[i];
				tp[i].x += theX;
				tp[i].y += theY;
			}

			bool clipped = false;
			if (theClipRect)
			{
				int cl = theClipRect->mX, ct = theClipRect->mY;
				int cr = cl + theClipRect->mWidth, cb = ct + theClipRect->mHeight;
				for (int i = 0; i < 4; i++)
					if (tp[i].x < cl || tp[i].x >= cr || tp[i].y < ct || tp[i].y >= cb)
						{ clipped = true; break; }
			}

			GLVertex vtx[4] = {
				{ tp[0].x, tp[0].y, 0, aColor, u1, v1 },
				{ tp[1].x, tp[1].y, 0, aColor, u1, v2 },
				{ tp[2].x, tp[2].y, 0, aColor, u2, v1 },
				{ tp[3].x, tp[3].y, 0, aColor, u2, v2 },
			};
			GfxBindTexture(tex, uvb);

			if (!clipped)
			{
				GfxBegin(GL_TRIANGLE_STRIP);
				GfxAddVertices(vtx, 4);
				GfxEnd();
			}
			else
			{
				VertexList vl;
				vl.push_back(vtx[0]); vl.push_back(vtx[1]);
				vl.push_back(vtx[3]); vl.push_back(vtx[2]);
				DrawPolyClipped(theClipRect, vl);
			}

			srcX += w; dstX += w;
		}
		srcY += h; dstY += h;
	}
}

void TextureData::BltTriangles(const TriVertex theVertices[][3], int theNumTriangles,
							   unsigned int theColor, float tx, float ty, bool clampUv, const uint8_t* theDrawModes)
{
	gDrawState.useTexture = 1;
	if (mMaxTotalU <= 1.0 && mMaxTotalV <= 1.0)
	{
		// Single-texture fast path
		TextureDataPiece& piece = mTextures[0];
		float halfU = 0.5f / piece.mWidth;
		float halfV = 0.5f / piece.mHeight;
		float midU = mMaxTotalU * 0.5f;
		float midV = mMaxTotalV * 0.5f;
		float uvb[4] = {
			std::min(halfU, midU),
			std::min(halfV, midV),
			std::max(mMaxTotalU - halfU, midU),
			std::max(mMaxTotalV - halfV, midV)
		};
		glActiveTexture(GL_TEXTURE0);
		GfxBindTexture(piece.mTexture, uvb, clampUv);

		GfxBegin(GL_TRIANGLES);
		GfxAddVertices(theVertices, theNumTriangles, theColor, tx, ty, mMaxTotalU, mMaxTotalV, theDrawModes);
		GfxEnd();
		return;
	}

	// Multi-texture path
	for (int tri = 0; tri < theNumTriangles; tri++)
	{
		TriVertex* tv = (TriVertex*)theVertices[tri];
		GLVertex vtx[3] = {
			{ tv[0].x+tx, tv[0].y+ty, 0, GetColorFromTriVertex(tv[0], theColor), tv[0].u*mMaxTotalU, tv[0].v*mMaxTotalV },
			{ tv[1].x+tx, tv[1].y+ty, 0, GetColorFromTriVertex(tv[1], theColor), tv[1].u*mMaxTotalU, tv[1].v*mMaxTotalV },
			{ tv[2].x+tx, tv[2].y+ty, 0, GetColorFromTriVertex(tv[2], theColor), tv[2].u*mMaxTotalU, tv[2].v*mMaxTotalV },
		};

		float minU = mMaxTotalU, minV = mMaxTotalV, maxU = 0, maxV = 0;
		for (int i = 0; i < 3; i++)
		{
			minU = std::min(minU, vtx[i].tu); maxU = std::max(maxU, vtx[i].tu);
			minV = std::min(minV, vtx[i].tv); maxV = std::max(maxV, vtx[i].tv);
		}

		VertexList master;
		master.push_back(vtx[0]); master.push_back(vtx[1]); master.push_back(vtx[2]);

		int aLeft   = std::max(0, (int)floorf(minU));
		int aTop    = std::max(0, (int)floorf(minV));
		int aRight  = std::min(mTexVecWidth,  (int)ceilf(maxU));
		int aBottom = std::min(mTexVecHeight, (int)ceilf(maxV));

		TextureDataPiece &std0 = mTextures[0];
		for (int i = aTop; i < aBottom; i++)
		{
			for (int j = aLeft; j < aRight; j++)
			{
				TextureDataPiece &piece = mTextures[i * mTexVecWidth + j];
				float halfU = 0.5f / piece.mWidth;
				float halfV = 0.5f / piece.mHeight;
				float uvb[4] = {
					std::min(halfU, 0.5f),
					std::min(halfV, 0.5f),
					std::max(1.0f - halfU, 0.5f),
					std::max(1.0f - halfV, 0.5f)
				};
				VertexList vl = master;
				for (int k = 0; k < 3; k++)
				{
					vl[k].tu -= j;
					vl[k].tv -= i;
					if (i == mTexVecHeight - 1)
						vl[k].tv *= (float)std0.mHeight / piece.mHeight;
					if (j == mTexVecWidth - 1)
						vl[k].tu *= (float)std0.mWidth / piece.mWidth;
				}
				DoPolyTextureClip(vl);
				if (vl.size() >= 3)
				{
					if (theDrawModes != nullptr && theDrawModes[tri] == Graphics::DRAWMODE_ADDITIVE)
						for (int k = 0; k < (int)vl.size(); k++)
							vl[k].sz = 1.0f;
					GfxBindTexture(piece.mTexture, uvb, clampUv);
					GfxBegin(GL_TRIANGLE_FAN);
					GfxAddVertices(vl);
					GfxEnd();
				}
			}
		}
	}
}

GLInterface::GLInterface(SexyAppBase* theApp)
{
	mApp = theApp;
	mWidth  = mApp->mWidth;
	mHeight = mApp->mHeight;
	mDisplayWidth  = mWidth;
	mDisplayHeight = mHeight;
	mPresentationRect = Rect(0, 0, mWidth, mHeight);
	mRefreshRate = 60;
	if (mApp != nullptr && mApp->mWindow != nullptr)
	{
		SDL_DisplayID aDisplayID = SDL_GetDisplayForWindow(mApp->mWindow.get());
		const SDL_DisplayMode* aMode = (aDisplayID != 0) ? SDL_GetCurrentDisplayMode(aDisplayID) : nullptr;
		if (aMode != nullptr && aMode->refresh_rate >= 30.0f)
		{
			mRefreshRate = static_cast<int>(std::lround(aMode->refresh_rate));
		}
	}
	mMillisecondsPerFrame = std::max(1, 1000 / mRefreshRate);
	mNextCursorX = mNextCursorY = 0;
	mCursorX = mCursorY = 0;

	mSystemFBO = 0;
	mOffscreenFBO = 0;
	mOffscreenTex = 0;
	mOffscreenWidth = 0;
	mOffscreenHeight = 0;
	mBlurFBO = 0;
	mBlurTex = 0;
	mBlurWidth = 0;
	mBlurHeight = 0;
	mUseOffscreenFBO = false;

	gVertexMode  = (GLenum)-1;
	gNumVertices = 0;
	gDrawCommands.clear();
	gAppliedStateValid = false;
	gAppliedTextureValid = false;
	gVertices.resize(MAX_VERTICES);
}

GLInterface::~GLInterface()
{
	mScreenImage.reset();
	GfxFlush();
	DestroyOffscreenBuffers();
	if (gPresentProgram != 0)
	{
		glDeleteProgram(gPresentProgram);
		gPresentProgram = 0;
	}
	if (gBlurProgram != 0)
	{
		glDeleteProgram(gBlurProgram);
		gBlurProgram = 0;
	}
	if (gFallbackPresentProgram != 0)
	{
		glDeleteProgram(gFallbackPresentProgram);
		gFallbackPresentProgram = 0;
	}
	if (gPresentVbo != 0)
	{
		glDeleteBuffers(1, &gPresentVbo);
		gPresentVbo = 0;
	}
	for (auto *img : mImageSet)
	{
		delete img->mRenderData;
		img->mRenderData = nullptr;
	}
}

void GLInterface::DestroyOffscreenBuffers()
{
	if (mOffscreenFBO != 0 || mBlurFBO != 0)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(mSystemFBO));
	}
	if (mBlurFBO != 0)
	{
		glDeleteFramebuffers(1, &mBlurFBO);
		mBlurFBO = 0;
	}
	if (mBlurTex != 0)
	{
		glDeleteTextures(1, &mBlurTex);
		mBlurTex = 0;
	}
	if (mOffscreenFBO != 0)
	{
		glDeleteFramebuffers(1, &mOffscreenFBO);
		mOffscreenFBO = 0;
	}
	if (mOffscreenTex != 0)
	{
		glDeleteTextures(1, &mOffscreenTex);
		mOffscreenTex = 0;
	}
	mOffscreenWidth = 0;
	mOffscreenHeight = 0;
	mBlurWidth = 0;
	mBlurHeight = 0;
	mUseOffscreenFBO = false;
}

void GLInterface::EnsureOffscreenBuffers(int theWidth, int theHeight)
{
	if (theWidth <= 0 || theHeight <= 0 || gPresentVbo == 0 || (gPresentProgram == 0 && gFallbackPresentProgram == 0))
	{
		DestroyOffscreenBuffers();
		return;
	}

	const int aMaxDim = std::max(64, MAX_TEXTURE_SIZE);
	const int aTargetW = std::clamp(theWidth, 1, aMaxDim);
	const int aTargetH = std::clamp(theHeight, 1, aMaxDim);

	GLint aCurrentFbo = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &aCurrentFbo);
	if (aCurrentFbo != static_cast<GLint>(mOffscreenFBO) && aCurrentFbo != static_cast<GLint>(mBlurFBO))
		mSystemFBO = aCurrentFbo;

	if (mUseOffscreenFBO && mOffscreenFBO != 0 && mOffscreenTex != 0
		&& mOffscreenWidth == aTargetW && mOffscreenHeight == aTargetH)
	{
		return;
	}

	DestroyOffscreenBuffers();

	glActiveTexture(GL_TEXTURE0);
	glGenTextures(1, &mOffscreenTex);
	glBindTexture(GL_TEXTURE_2D, mOffscreenTex);
	// GLES 2.0 NPOT textures strictly require CLAMP_TO_EDGE and non-mipmapped filtering.
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, aTargetW, aTargetH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

	glGenFramebuffers(1, &mOffscreenFBO);
	glBindFramebuffer(GL_FRAMEBUFFER, mOffscreenFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mOffscreenTex, 0);

	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
	{
		Sexy::LogErrorLn("Offscreen Retina FBO incomplete ({}x{}), falling back to direct rendering.", aTargetW, aTargetH);
		DestroyOffscreenBuffers();
		gAppliedTextureValid = false;
		return;
	}

	mOffscreenWidth = aTargetW;
	mOffscreenHeight = aTargetH;
	mUseOffscreenFBO = true;

	glViewport(0, 0, mOffscreenWidth, mOffscreenHeight);
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);

	// Quarter-resolution intermediate FBO for buttery-smooth 2-pass separable Gaussian ambient blur
	const int aBlurW = std::clamp(aTargetW / 4, 64, 512);
	const int aBlurH = std::clamp(aTargetH / 4, 64, 512);
	glGenTextures(1, &mBlurTex);
	glBindTexture(GL_TEXTURE_2D, mBlurTex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, aBlurW, aBlurH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

	glGenFramebuffers(1, &mBlurFBO);
	glBindFramebuffer(GL_FRAMEBUFFER, mBlurFBO);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mBlurTex, 0);

	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, mOffscreenFBO);
		glDeleteFramebuffers(1, &mBlurFBO);
		glDeleteTextures(1, &mBlurTex);
		mBlurFBO = 0;
		mBlurTex = 0;
		mBlurWidth = 0;
		mBlurHeight = 0;
	}
	else
	{
		mBlurWidth = aBlurW;
		mBlurHeight = aBlurH;
	}

	glBindFramebuffer(GL_FRAMEBUFFER, mOffscreenFBO);
	glViewport(0, 0, mOffscreenWidth, mOffscreenHeight);
	gAppliedTextureValid = false;
}

void GLInterface::RestoreSceneGLState()
{
	const DisplayMetrics& aMetrics = GetDisplayMetrics();

	glUseProgram(gProgram);
	float ortho[16];
	MakeOrthoMatrix(
		aMetrics.mViewLeft,
		aMetrics.mViewLeft + aMetrics.mViewWidth,
		aMetrics.mViewHeight,
		0.0f,
		-10.0f,
		10.0f,
		ortho);
	glUniformMatrix4fv(gUfViewProjMtx, 1, GL_FALSE, ortho);
	glUniform1i(gUfTexture, 0);

	glBindBuffer(GL_ARRAY_BUFFER, gVbo);
	glVertexAttribPointer(0, 3, GL_FLOAT,        GL_FALSE, sizeof(GLVertex), (const void*)0);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE,  sizeof(GLVertex), (const void*)(sizeof(float) * 3));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(2, 2, GL_FLOAT,        GL_FALSE, sizeof(GLVertex), (const void*)(sizeof(float) * 3 + sizeof(uint32_t)));
	glEnableVertexAttribArray(2);

	glEnable(GL_BLEND);
	gAppliedStateValid = false;
	gAppliedTextureValid = false;
}

void GLInterface::PushWorldCamera(float theZoom, float thePanX, float thePanY)
{
	if (gProgram == 0)
		return;

	GfxFlush();

	const DisplayMetrics& aMetrics = GetDisplayMetrics();
	const float aZoom = std::max(theZoom, 0.01f);
	const float aLeft = (aMetrics.mViewLeft - thePanX) / aZoom;
	const float aRight = (aMetrics.mViewLeft + aMetrics.mViewWidth - thePanX) / aZoom;
	const float aTop = (0.0f - thePanY) / aZoom;
	const float aBottom = (aMetrics.mViewHeight - thePanY) / aZoom;

	glUseProgram(gProgram);
	float ortho[16];
	MakeOrthoMatrix(aLeft, aRight, aBottom, aTop, -10.0f, 10.0f, ortho);
	glUniformMatrix4fv(gUfViewProjMtx, 1, GL_FALSE, ortho);
}

void GLInterface::PopWorldCamera()
{
	if (gProgram == 0)
		return;

	GfxFlush();

	const DisplayMetrics& aMetrics = GetDisplayMetrics();
	glUseProgram(gProgram);
	float ortho[16];
	MakeOrthoMatrix(
		aMetrics.mViewLeft,
		aMetrics.mViewLeft + aMetrics.mViewWidth,
		aMetrics.mViewHeight,
		0.0f,
		-10.0f,
		10.0f,
		ortho);
	glUniformMatrix4fv(gUfViewProjMtx, 1, GL_FALSE, ortho);
}

void GLInterface::PresentOffscreenFrame()
{
	const DisplayMetrics& aMetrics = GetDisplayMetrics();
	const int physW = aMetrics.mPhysicalWidth;
	const int physH = aMetrics.mPhysicalHeight;
	const Rect& aMain = aMetrics.mMainViewportPhys;
	const int glMainY = physH - aMain.mY - aMain.mHeight;
	const bool aNeedAmbientBlur =
		aMain.mX > 0 || aMain.mY > 0 || aMain.mWidth < physW || aMain.mHeight < physH;

	glDisable(GL_BLEND);
	glActiveTexture(GL_TEXTURE0);

	glBindBuffer(GL_ARRAY_BUFFER, gPresentVbo);
	glDisableVertexAttribArray(2);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, (const void*)0);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, (const void*)(sizeof(float) * 2));
	glEnableVertexAttribArray(1);

	if (aNeedAmbientBlur)
	{
		// Compute Aspect-Fill UV crop so the blurred backdrop fills 100% of the screen without distortion
		const float srcAspect = static_cast<float>(mOffscreenWidth) / static_cast<float>(std::max(mOffscreenHeight, 1));
		const float dstAspect = static_cast<float>(physW) / static_cast<float>(std::max(physH, 1));
		float uMin = 0.0f, uMax = 1.0f, vMin = 0.0f, vMax = 1.0f;
		if (dstAspect > srcAspect)
		{
			const float vSpan = srcAspect / dstAspect;
			vMin = 0.5f - vSpan * 0.5f;
			vMax = 0.5f + vSpan * 0.5f;
		}
		else if (dstAspect < srcAspect)
		{
			const float uSpan = dstAspect / srcAspect;
			uMin = 0.5f - uSpan * 0.5f;
			uMax = 0.5f + uSpan * 0.5f;
		}

		const float mainUvX0 = static_cast<float>(aMain.mX) / static_cast<float>(physW);
		const float mainUvY0 = static_cast<float>(glMainY) / static_cast<float>(physH);
		const float mainUvX1 = static_cast<float>(aMain.mX + aMain.mWidth) / static_cast<float>(physW);
		const float mainUvY1 = static_cast<float>(glMainY + aMain.mHeight) / static_cast<float>(physH);

		if (gBlurProgram != 0 && mBlurFBO != 0 && mBlurTex != 0)
		{
			// Pass 1A: Downsample + horizontal 9-tap Gaussian into quarter-res blur FBO
			glBindFramebuffer(GL_FRAMEBUFFER, mBlurFBO);
			glViewport(0, 0, mBlurWidth, mBlurHeight);
			glUseProgram(gBlurProgram);
			glBindTexture(GL_TEXTURE_2D, mOffscreenTex);
			glUniform1i(gUfBlurTex, 0);
			glUniform4f(gUfBlurUvRect, 0.0f, 0.0f, 1.0f, 1.0f);
			glUniform2f(gUfBlurDir, 2.0f / static_cast<float>(mBlurWidth), 0.0f);
			glUniform1i(gUfBlurApplyGrading, 0);
			glUniform1f(gUfBlurBrightness, 1.0f);
			glUniform4f(gUfBlurMainRectUv, mainUvX0, mainUvY0, mainUvX1, mainUvY1);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

			// Pass 1B: Vertical 9-tap Gaussian + Aspect-Fill + dimming + vignette + soft edge shadow
			glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(mSystemFBO));
			glViewport(0, 0, physW, physH);
			glBindTexture(GL_TEXTURE_2D, mBlurTex);
			glUniform4f(gUfBlurUvRect, uMin, vMin, uMax, vMax);
			glUniform2f(gUfBlurDir, 0.0f, 2.0f / static_cast<float>(mBlurHeight));
			glUniform1i(gUfBlurApplyGrading, 1);
			glUniform1f(gUfBlurBrightness, 0.50f);
			glUniform4f(gUfBlurMainRectUv, mainUvX0, mainUvY0, mainUvX1, mainUvY1);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		}
		else if (gBlurProgram != 0)
		{
			// Single-pass blur fallback if quarter-res blur FBO was unavailable
			glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(mSystemFBO));
			glViewport(0, 0, physW, physH);
			glUseProgram(gBlurProgram);
			glBindTexture(GL_TEXTURE_2D, mOffscreenTex);
			glUniform1i(gUfBlurTex, 0);
			glUniform4f(gUfBlurUvRect, uMin, vMin, uMax, vMax);
			glUniform2f(gUfBlurDir, 4.0f / static_cast<float>(mOffscreenWidth), 4.0f / static_cast<float>(mOffscreenHeight));
			glUniform1i(gUfBlurApplyGrading, 1);
			glUniform1f(gUfBlurBrightness, 0.50f);
			glUniform4f(gUfBlurMainRectUv, mainUvX0, mainUvY0, mainUvX1, mainUvY1);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		}
		else if (gFallbackPresentProgram != 0)
		{
			// Safe passthrough dimmed Aspect-Fill fallback
			glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(mSystemFBO));
			glViewport(0, 0, physW, physH);
			glUseProgram(gFallbackPresentProgram);
			glBindTexture(GL_TEXTURE_2D, mOffscreenTex);
			glUniform1i(gUfFallbackTex, 0);
			glUniform4f(gUfFallbackUvRect, uMin, vMin, uMax, vMax);
			glUniform1f(gUfFallbackBrightness, 0.48f);
			glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
		}
	}
	else
	{
		glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(mSystemFBO));
	}

	// Pass 2: Crisp Retina main frame with optional lightweight CAS sharpening
	glViewport(aMain.mX, glMainY, aMain.mWidth, aMain.mHeight);
	glBindTexture(GL_TEXTURE_2D, mOffscreenTex);
	if (gPresentProgram != 0)
	{
		glUseProgram(gPresentProgram);
		glUniform1i(gUfPresentTex, 0);
		glUniform2f(gUfPresentTexelSize, 1.0f / static_cast<float>(mOffscreenWidth), 1.0f / static_cast<float>(mOffscreenHeight));
		glUniform1f(gUfPresentSharpen, gEnableSharpening ? 0.60f : 0.0f);
		glUniform1f(gUfPresentEdgeFeather, aNeedAmbientBlur ? 1.0f : 0.0f);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	}
	else if (gFallbackPresentProgram != 0)
	{
		glUseProgram(gFallbackPresentProgram);
		glUniform1i(gUfFallbackTex, 0);
		glUniform4f(gUfFallbackUvRect, 0.0f, 0.0f, 1.0f, 1.0f);
		glUniform1f(gUfFallbackBrightness, 1.0f);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	}
}

void GLInterface::SetDrawMode(int theDrawMode)
{
	if (theDrawMode == Graphics::DRAWMODE_NORMAL)
		SetBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	else
		SetBlendFunc(GL_SRC_ALPHA, GL_ONE);
}

void GLInterface::AddGLImage(GLImage* theGLImage)
{
	std::scoped_lock lk(mCritSect);
	mGLImageSet.insert(theGLImage);
}

void GLInterface::RemoveGLImage(GLImage* theGLImage)
{
	std::scoped_lock lk(mCritSect);
	mGLImageSet.erase(theGLImage);
}

void GLInterface::Remove3DData(MemoryImage* theImage)
{
	if (theImage->mRenderData)
	{
		delete theImage->mRenderData;
		theImage->mRenderData = nullptr;
		std::scoped_lock lk(mCritSect);
		mImageSet.erase(theImage);
	}
}

GLImage* GLInterface::GetScreenImage() { return mScreenImage.get(); }

bool GLInterface::SyncDisplayState(bool theNotifyWidgetManager)
{
	GfxFlush();

#ifdef __SWITCH__
	int width = 1280, height = 720;
	int windowWidth = width, windowHeight = height;
	Rect aSafeWin(0, 0, windowWidth, windowHeight);
#else
	if (!mApp->mWindow)
		return false;

	int width = 0, height = 0;
	SDL_GetWindowSizeInPixels(mApp->mWindow.get(), &width, &height);
	if (width <= 0 || height <= 0)
		return false;

	int windowWidth = width, windowHeight = height;
	SDL_GetWindowSize(mApp->mWindow.get(), &windowWidth, &windowHeight);
	if (windowWidth <= 0 || windowHeight <= 0)
		return false;

	Rect aSafeWin(0, 0, windowWidth, windowHeight);
	SDL_Rect aSafeSDL{};
	if (SDL_GetWindowSafeArea(mApp->mWindow.get(), &aSafeSDL) && aSafeSDL.w > 0 && aSafeSDL.h > 0)
		aSafeWin = Rect(aSafeSDL.x, aSafeSDL.y, aSafeSDL.w, aSafeSDL.h);
#endif

	const bool aEnableImmersive = (PVZP_TARGET_IOS != 0);
	const bool aWantsWidescreen = mApp->WantsWidescreenMode();
	const int aBackdropLeft = mApp->GetWidescreenBackdropLeft();
	const int aBackdropWidth = mApp->GetWidescreenBackdropWidth();

	const bool aChanged = UpdateDisplayMetrics(
		width,
		height,
		windowWidth,
		windowHeight,
		aSafeWin,
		aWantsWidescreen,
		aBackdropLeft,
		aBackdropWidth,
		aEnableImmersive);

	const DisplayMetrics& aMetrics = GetDisplayMetrics();
	mPresentationRect = aMetrics.mMainViewportWindow;

	if (aEnableImmersive)
	{
		EnsureOffscreenBuffers(aMetrics.mMainViewportPhys.mWidth, aMetrics.mMainViewportPhys.mHeight);
	}
	else if (mUseOffscreenFBO)
	{
		DestroyOffscreenBuffers();
	}

	if (mUseOffscreenFBO)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, mOffscreenFBO);
		glViewport(0, 0, mOffscreenWidth, mOffscreenHeight);
	}
	else
	{
		const Rect& aMain = aMetrics.mMainViewportPhys;
		const int glY = aMetrics.mPhysicalHeight - aMain.mY - aMain.mHeight;
		glViewport(aMain.mX, glY, aMain.mWidth, aMain.mHeight);
	}

	RestoreSceneGLState();

	if (aChanged && theNotifyWidgetManager && mApp->mWidgetManager != nullptr)
	{
		mApp->mWidgetManager->Resize(mApp->mScreenBounds, mPresentationRect);
		mApp->mWidgetManager->MarkAllDirty();
	}

	return aChanged;
}

void GLInterface::BeginFrame()
{
	SyncDisplayState(true);
}

void GLInterface::UpdateViewport()
{
	SyncDisplayState(false);
}

int GLInterface::Init(bool IsWindowed)
{
	GfxFlush();
	PlatformGLInit();

	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &mSystemFBO);

	gProgram = shaderLoad(SHADER_CODE);
	if (gProgram == 0)
		return 0;
	gUfViewProjMtx = glGetUniformLocation(gProgram, "u_viewProj");
	gUfTexture     = glGetUniformLocation(gProgram, "u_texture");
	gUfUseTexture  = glGetUniformLocation(gProgram, "u_useTexture");
	gUfUvBounds    = glGetUniformLocation(gProgram, "u_uvBounds");
	gUfClampUvEnabled = glGetUniformLocation(gProgram, "u_clampUvEnabled");
	gUfMixedBlend  = glGetUniformLocation(gProgram, "u_mixedBlend");

	// Compile optional post-process shaders (non-fatal; safe fallback on any failure)
	static constexpr float kQuadVerts[16] = {
		-1.0f, -1.0f, 0.0f, 0.0f,
		-1.0f,  1.0f, 0.0f, 1.0f,
		 1.0f, -1.0f, 1.0f, 0.0f,
		 1.0f,  1.0f, 1.0f, 1.0f
	};
	glGenBuffers(1, &gPresentVbo);
	glBindBuffer(GL_ARRAY_BUFFER, gPresentVbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(kQuadVerts), kQuadVerts, GL_STATIC_DRAW);

	gFallbackPresentProgram = shaderLoadOptional(PRESENT_FALLBACK_SHADER_CODE);
	if (gFallbackPresentProgram != 0)
	{
		gUfFallbackTex        = glGetUniformLocation(gFallbackPresentProgram, "u_texture");
		gUfFallbackUvRect     = glGetUniformLocation(gFallbackPresentProgram, "u_uvRect");
		gUfFallbackBrightness = glGetUniformLocation(gFallbackPresentProgram, "u_brightness");
	}

	gPresentProgram = shaderLoadOptional(PRESENT_CAS_SHADER_CODE);
	if (gPresentProgram != 0)
	{
		gUfPresentTex         = glGetUniformLocation(gPresentProgram, "u_texture");
		gUfPresentTexelSize   = glGetUniformLocation(gPresentProgram, "u_texelSize");
		gUfPresentSharpen     = glGetUniformLocation(gPresentProgram, "u_sharpenStrength");
		gUfPresentEdgeFeather = glGetUniformLocation(gPresentProgram, "u_edgeFeather");
	}

	gBlurProgram = shaderLoadOptional(AMBIENT_BLUR_SHADER_CODE);
	if (gBlurProgram != 0)
	{
		gUfBlurTex          = glGetUniformLocation(gBlurProgram, "u_texture");
		gUfBlurUvRect       = glGetUniformLocation(gBlurProgram, "u_uvRect");
		gUfBlurDir          = glGetUniformLocation(gBlurProgram, "u_blurDir");
		gUfBlurApplyGrading = glGetUniformLocation(gBlurProgram, "u_applyGrading");
		gUfBlurBrightness   = glGetUniformLocation(gBlurProgram, "u_brightness");
		gUfBlurMainRectUv   = glGetUniformLocation(gBlurProgram, "u_mainRectUv");
	}

	glGenBuffers(1, &gVbo);
	glBindBuffer(GL_ARRAY_BUFFER, gVbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(GLVertex) * MAX_VERTICES, nullptr, GL_DYNAMIC_DRAW);

	glVertexAttribPointer(0, 3, GL_FLOAT,         GL_FALSE, sizeof(GLVertex), (const void*)0);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE,  GL_TRUE,  sizeof(GLVertex), (const void*)(sizeof(float)*3));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(2, 2, GL_FLOAT,         GL_FALSE, sizeof(GLVertex), (const void*)(sizeof(float)*3 + sizeof(uint32_t)));
	glEnableVertexAttribArray(2);

	int aMaxSize;
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &aMaxSize);
	MAX_TEXTURE_SIZE = aMaxSize;

	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT);

	gTextureSizeMustBePow2 = false;
	gMinTextureWidth  = 8;
	gMinTextureHeight = 8;
	gMaxTextureWidth  = aMaxSize;
	gMaxTextureHeight = aMaxSize;
	gSupportedPixelFormats = PixelFormat_A8R8G8B8 | PixelFormat_A4R4G4B4 | PixelFormat_R5G6B5 | PixelFormat_Palette8;
	gLinearFilter = (PVZP_TARGET_IOS != 0);

	glUseProgram(gProgram);
	float ortho[16];
	MakeOrthoMatrix(0, (float)mWidth, (float)mHeight, 0, -10, 10, ortho);
	glUniformMatrix4fv(gUfViewProjMtx, 1, GL_FALSE, ortho);
	glUniform1i(gUfTexture, 0);
	glUniform1i(gUfClampUvEnabled, 1);
	glUniform1i(gUfMixedBlend, 0);
	gDrawState = {};
	gAppliedStateValid = false;
	gAppliedTextureValid = false;

	glEnable(GL_BLEND);
	glDisable(GL_DITHER);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_FRAMEBUFFER_SRGB); // Prevent double gamma correction (already sRGB passthrough)
	glGetError(); // clear GL_INVALID_ENUM on pure GLES implementations

	mRGBBits   = 32;
	mRedBits   = 8; mGreenBits = 8; mBlueBits  = 8;
	mRedShift  = 0; mGreenShift = 8; mBlueShift = 16;
	mRedMask   = 0xFFu << mRedShift;
	mGreenMask = 0xFFu << mGreenShift;
	mBlueMask  = 0xFFu << mBlueShift;

	SetVideoOnlyDraw(false);
	return 1;
}

bool GLInterface::Redraw(Rect*)
{
	Flush();
	return true;
}

void GLInterface::SetVideoOnlyDraw(bool)
{
	mScreenImage = std::make_unique<GLImage>(this);
	mScreenImage->mWidth  = mWidth;
	mScreenImage->mHeight = mHeight;
	mScreenImage->SetImageMode(false, false);
}

void GLInterface::SetCursorPos(int x, int y)
{
	mNextCursorX = x;
	mNextCursorY = y;
}

bool GLInterface::PreDraw()
{
	SetMixedBlendMode(false);
	SetBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	return true;
}

void GLInterface::Flush()
{
	GfxFlush();

	if (mUseOffscreenFBO && mOffscreenFBO != 0 && mOffscreenTex != 0)
	{
		PresentOffscreenFrame();
#ifdef __SWITCH__
		eglSwapBuffers(mApp->mWindow, mApp->mSurface);
#else
		SDL_GL_SwapWindow(mApp->mWindow.get());
#endif
		// Rebind offscreen FBO and clear for the next frame
		glBindFramebuffer(GL_FRAMEBUFFER, mOffscreenFBO);
		glViewport(0, 0, mOffscreenWidth, mOffscreenHeight);
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		RestoreSceneGLState();
		return;
	}

#ifdef __SWITCH__
	eglSwapBuffers(mApp->mWindow, mApp->mSurface);
#else
	SDL_GL_SwapWindow(mApp->mWindow.get());
#endif
#ifndef __EMSCRIPTEN__
	// Clear back buffer after swap (content undefined)
	glClear(GL_COLOR_BUFFER_BIT);
#endif // Emscripten: browser composites after rAF, no clear needed
}

bool GLInterface::CreateImageTexture(MemoryImage *theImage)
{
	if (theImage->mRenderData == nullptr)
	{
		theImage->mRenderData = new TextureData();
		std::scoped_lock lk(mCritSect);
		mImageSet.insert(theImage);
	}

	TextureData *data = theImage->mRenderData;
	data->CheckCreateTextures(theImage);

	return data->mPixelFormat != PixelFormat_Unknown;
}

bool GLInterface::RecoverBits(MemoryImage* theImage)
{
	GfxFlush();
	gAppliedTextureValid = false;
	if (!theImage->mRenderData) return false;

	TextureData* data = theImage->mRenderData;
	if (data->mBitsChangedCount != theImage->mBitsChangedCount) return false;
	if (data->mPixelFormat != PixelFormat_A8R8G8B8 && !theImage->mFilePath.empty()) return false;

	GLint aPrevFbo = 0;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &aPrevFbo);

	for (int row = 0; row < data->mTexVecHeight; row++)
	{
		for (int col = 0; col < data->mTexVecWidth; col++)
		{
			TextureDataPiece &piece = data->mTextures[row * data->mTexVecWidth + col];
			int offx = col * data->mTexPieceWidth;
			int offy = row * data->mTexPieceHeight;
			int w = std::min(theImage->mWidth  - offx, piece.mWidth);
			int h = std::min(theImage->mHeight - offy, piece.mHeight);

			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, piece.mTexture);

			// FBO readback (ES 2.0 has no glGetTexImage)
			GLuint fbo;
			glGenFramebuffers(1, &fbo);
			glBindFramebuffer(GL_FRAMEBUFFER, fbo);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, piece.mTexture, 0);

			if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			{
				glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(aPrevFbo));
				glDeleteFramebuffers(1, &fbo);
				return false;
			}

			std::vector<uint32_t> buf(w * h);
			glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, buf.data());

			glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(aPrevFbo));
			glDeleteFramebuffers(1, &fbo);

			uint32_t* dst = theImage->GetBits() + offy * theImage->GetWidth() + offx;
			const uint32_t* src = buf.data();
			for (int r = 0; r < h; r++)
			{
				for (int c = 0; c < w; c++)
					dst[c] = RgbaToArgb(src[c]);
				src += w;
				dst += theImage->GetWidth();
			}
		}
	}
	return true;
}

void GLInterface::PushTransform(const SexyMatrix3 &theTransform, bool concatenate)
{
	if (mTransformStack.empty() || !concatenate)
		mTransformStack.push_back(theTransform);
	else
		mTransformStack.push_back(theTransform * mTransformStack.back());
}

void GLInterface::PopTransform()
{
	if (!mTransformStack.empty())
		mTransformStack.pop_back();
}

void GLInterface::Blt(Image* theImage, float theX, float theY,
	const Rect& theSrcRect, const Color& theColor, int theDrawMode, bool linearFilter)
{
	if (!mTransformStack.empty())
	{
		BltClipF(theImage, theX, theY, theSrcRect, nullptr, theColor, theDrawMode, linearFilter);
		return;
	}
	if (!PreDraw()) return;

	MemoryImage* mem = (MemoryImage*)theImage;
	if (!CreateImageTexture(mem)) return;

	SetDrawMode(theDrawMode);
	SetLinearFilter(linearFilter);
	mem->mRenderData->Blt(theX, theY, theSrcRect, theColor);
}

void GLInterface::BltClipF(Image* theImage, float theX, float theY,
	const Rect& theSrcRect, const Rect *theClipRect, const Color& theColor, int theDrawMode, bool linearFilter)
{
	SexyTransform2D t;
	t.Translate(theX, theY);
	BltTransformed(theImage, theClipRect, theColor, theDrawMode, theSrcRect, t, linearFilter);
}

void GLInterface::BltMirror(Image* theImage, float theX, float theY,
	const Rect& theSrcRect, const Color& theColor, int theDrawMode, bool linearFilter)
{
	SexyTransform2D t;
	t.Translate(-theSrcRect.mWidth, 0);
	t.Scale(-1, 1);
	t.Translate(theX, theY);
	BltTransformed(theImage, nullptr, theColor, theDrawMode, theSrcRect, t, linearFilter);
}

void GLInterface::StretchBlt(Image* theImage, const Rect& theDestRect,
	const Rect& theSrcRect, const Rect* theClipRect, const Color &theColor,
	int theDrawMode, bool fastStretch, bool mirror)
{
	float xs = (float)theDestRect.mWidth  / theSrcRect.mWidth;
	float ys = (float)theDestRect.mHeight / theSrcRect.mHeight;

	SexyTransform2D t;
	if (mirror)
	{
		t.Translate(-theSrcRect.mWidth, 0);
		t.Scale(-xs, ys);
	}
	else
		t.Scale(xs, ys);

	t.Translate(theDestRect.mX, theDestRect.mY);
	BltTransformed(theImage, theClipRect, theColor, theDrawMode, theSrcRect, t, !fastStretch);
}

void GLInterface::BltRotated(Image* theImage, float theX, float theY,
	const Rect* theClipRect, const Color& theColor, int theDrawMode,
	double theRot, float theRotCenterX, float theRotCenterY, const Rect& theSrcRect)
{
	SexyTransform2D t;
	t.Translate(-theRotCenterX, -theRotCenterY);
	t.RotateRad(theRot);
	t.Translate(theX + theRotCenterX, theY + theRotCenterY);
	BltTransformed(theImage, theClipRect, theColor, theDrawMode, theSrcRect, t, true);
}

void GLInterface::BltTransformed(Image* theImage, const Rect* theClipRect,
	const Color& theColor, int theDrawMode, const Rect &theSrcRect,
	const SexyMatrix3 &theTransform, bool linearFilter, float theX, float theY, bool center)
{
	if (!PreDraw()) return;

	MemoryImage* mem = (MemoryImage*)theImage;
	if (!CreateImageTexture(mem)) return;

	SetDrawMode(theDrawMode);
	SetLinearFilter(linearFilter);
	TextureData *data = mem->mRenderData;

	if (!mTransformStack.empty())
	{
		if (theX != 0 || theY != 0)
		{
			SexyTransform2D t;
			if (center) t.Translate(-theSrcRect.mWidth / 2.0f, -theSrcRect.mHeight / 2.0f);
			t = theTransform * t;
			t.Translate(theX, theY);
			t = mTransformStack.back() * t;
			data->BltTransformed(t, theSrcRect, theColor, theClipRect);
		}
		else
		{
			SexyTransform2D t = mTransformStack.back() * theTransform;
			data->BltTransformed(t, theSrcRect, theColor, theClipRect, theX, theY, center);
		}
	}
	else
	{
		data->BltTransformed(theTransform, theSrcRect, theColor, theClipRect, theX, theY, center);
	}
}

void GLInterface::DrawLine(double x1, double y1, double x2, double y2,
	const Color& theColor, int theDrawMode)
{
	if (!PreDraw()) return;
	SetDrawMode(theDrawMode);

	float fx1 = x1, fy1 = y1, fx2 = x2, fy2 = y2;
	if (!mTransformStack.empty())
	{
		SexyVector2 p1(x1, y1), p2(x2, y2);
		p1 = mTransformStack.back() * p1;
		p2 = mTransformStack.back() * p2;
		fx1 = p1.x; fy1 = p1.y; fx2 = p2.x; fy2 = p2.y;
	}

	gDrawState.useTexture = 0;
	uint32_t c = theColor.ToGLColor();
	GLVertex v[3] = {
		{ fx1, fy1, 0, c, 0, 0 },
		{ fx2, fy2, 0, c, 0, 0 },
		{ fx2 + 0.5f, fy2 + 0.5f, 0, c, 0, 0 },
	};
	GfxBegin(GL_LINE_STRIP);
	GfxAddVertices(v, 3);
	GfxEnd();
}

void GLInterface::FillRect(const Rect& theRect, const Color& theColor, int theDrawMode)
{
	if (!PreDraw()) return;
	SetDrawMode(theDrawMode);

	float x = theRect.mX, y = theRect.mY;
	float w = theRect.mWidth,     h = theRect.mHeight;
	uint32_t c = theColor.ToGLColor();

	GLVertex v[4] = {
		{ x,     y,     0, c, 0, 0 },
		{ x,     y + h, 0, c, 0, 0 },
		{ x + w, y,     0, c, 0, 0 },
		{ x + w, y + h, 0, c, 0, 0 },
	};

	if (!mTransformStack.empty())
	{
		SexyVector2 p[4] = { {x, y}, {x, y+h}, {x+w, y}, {x+w, y+h} };
		for (int i = 0; i < 4; i++)
		{
			p[i] = mTransformStack.back() * p[i];
			v[i].sx = p[i].x;
			v[i].sy = p[i].y;
		}
	}

	gDrawState.useTexture = 0;
	GfxBegin(GL_TRIANGLE_STRIP);
	GfxAddVertices(v, 4);
	GfxEnd();
}

void GLInterface::DrawTriangle(const TriVertex &p1, const TriVertex &p2, const TriVertex &p3,
	const Color &theColor, int theDrawMode)
{
	if (!PreDraw()) return;
	SetDrawMode(theDrawMode);

	uint32_t c = theColor.ToGLColor();
	gDrawState.useTexture = 0;

	GLVertex v[3] = {
		{ p1.x, p1.y, 0, GetColorFromTriVertex(p1, c), 0, 0 },
		{ p2.x, p2.y, 0, GetColorFromTriVertex(p2, c), 0, 0 },
		{ p3.x, p3.y, 0, GetColorFromTriVertex(p3, c), 0, 0 },
	};
	GfxBegin(GL_TRIANGLE_STRIP);
	GfxAddVertices(v, 3);
	GfxEnd();
}

void GLInterface::DrawTriangleTex(const TriVertex &p1, const TriVertex &p2, const TriVertex &p3,
	const Color &theColor, int theDrawMode, Image *theTexture, bool blend)
{
	TriVertex arr[1][3] = { {p1, p2, p3} };
	DrawTrianglesTex(arr, 1, theColor, theDrawMode, theTexture, blend);
}

void GLInterface::DrawTrianglesTex(const TriVertex theVertices[][3], int theNumTriangles,
	const Color &theColor, int theDrawMode, Image *theTexture, float tx, float ty, bool blend)
{
	if (!PreDraw()) return;

	MemoryImage* mem = (MemoryImage*)theTexture;
	if (!CreateImageTexture(mem)) return;

	SetDrawMode(theDrawMode);
	SetLinearFilter(blend);

	uint32_t c = theColor.ToGLColor();
	bool clampUv = (mem->mRenderFlags & RenderImageFlag_Repeat) == 0;
	mem->mRenderData->BltTriangles(theVertices, theNumTriangles, c, tx, ty, clampUv);
}

void GLInterface::DrawTrianglesTexMixed(const TriVertex theVertices[][3], int theNumTriangles,
	const Color &theColor, Image *theTexture, const uint8_t* theDrawModes, float tx, float ty, bool blend)
{
	if (!PreDraw()) return;

	MemoryImage* mem = (MemoryImage*)theTexture;
	if (!CreateImageTexture(mem)) return;

	SetMixedBlendMode(true);
	SetBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	SetLinearFilter(blend);

	uint32_t c = theColor.ToGLColor();
	bool clampUv = (mem->mRenderFlags & RenderImageFlag_Repeat) == 0;
	mem->mRenderData->BltTriangles(theVertices, theNumTriangles, c, tx, ty, clampUv, theDrawModes);

	SetMixedBlendMode(false);
	SetBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void GLInterface::DrawTrianglesTexStrip(const TriVertex theVertices[], int theNumTriangles,
	const Color &theColor, int theDrawMode, Image *theTexture, float tx, float ty, bool blend)
{
	TriVertex batch[100][3];
	int done = 0;
	while (done < theNumTriangles)
	{
		int n = std::min(100, theNumTriangles - done);
		for (int i = 0; i < n; i++)
		{
			batch[i][0] = theVertices[done];
			batch[i][1] = theVertices[done + 1];
			batch[i][2] = theVertices[done + 2];
			done++;
		}
		DrawTrianglesTex(batch, n, theColor, theDrawMode, theTexture, tx, ty, blend);
	}
}

void GLInterface::FillPoly(const Point theVertices[], int theNumVertices,
	const Rect *theClipRect, const Color &theColor, int theDrawMode, int tx, int ty)
{
	if (theNumVertices < 3) return;
	if (!PreDraw()) return;
	SetDrawMode(theDrawMode);

	uint32_t c = theColor.ToGLColor();
	gDrawState.useTexture = 0;

	VertexList vl;
	for (int i = 0; i < theNumVertices; i++)
	{
		GLVertex v = { theVertices[i].mX + (float)tx, theVertices[i].mY + (float)ty, 0, c, 0, 0 };
		if (!mTransformStack.empty())
		{
			SexyVector2 p(v.sx, v.sy);
			p = mTransformStack.back() * p;
			v.sx = p.x; v.sy = p.y;
		}
		vl.push_back(v);
	}

	if (theClipRect)
		DrawPolyClipped(theClipRect, vl);
	else
	{
		GfxBegin(GL_TRIANGLE_FAN);
		GfxAddVertices(vl);
		GfxEnd();
	}
}
