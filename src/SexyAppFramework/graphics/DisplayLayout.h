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

#ifndef __DISPLAYLAYOUT_H__
#define __DISPLAYLAYOUT_H__

#include <SDL3/SDL.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

// Standard iOS platform detection (avoids deprecated __IPHONEOS__-only checks)
#if (defined(TARGET_OS_IOS) && TARGET_OS_IOS) || defined(SDL_PLATFORM_IOS)
#define PVZP_TARGET_IOS 1
#else
#define PVZP_TARGET_IOS 0
#endif

#include "misc/Rect.h"

namespace Sexy
{

// Global toggle for lightweight CAS-style sharpening in final Retina output (default ON)
extern bool gEnableSharpening;

// Safe area insets and usable safe rectangle in current game logical coordinates
struct SafeAreaInsets
{
	float mLeft = 0.0f;
	float mRight = 0.0f;
	float mTop = 0.0f;
	float mBottom = 0.0f;

	float mSafeX = 0.0f;
	float mSafeY = 0.0f;
	float mSafeWidth = 800.0f;
	float mSafeHeight = 600.0f;
};

struct DisplayMetrics
{
	// Native physical pixel resolution (Retina pixels on iOS)
	int mPhysicalWidth = 800;
	int mPhysicalHeight = 600;

	// SDL window point dimensions (mouse/touch & SDL_GetWindowSafeArea space)
	int mWindowWidth = 800;
	int mWindowHeight = 600;

	float mPixelScaleX = 1.0f;
	float mPixelScaleY = 1.0f;

	// True when the iOS full-screen immersive pipeline (widescreen + ambient blur + Retina FBO) is enabled
	bool mImmersiveFullscreen = false;

	// True when currently rendering a wide-background battle scene in true widescreen
	bool mWidescreenActive = false;

	// Active logical orthographic viewport: [mViewLeft, mViewLeft + mViewWidth] x [0, mViewHeight]
	float mViewLeft = 0.0f;
	float mViewWidth = 800.0f;
	float mViewHeight = 600.0f;

	// Target widescreen logical width for current display aspect ratio, clamped to [800, backdropWidth]
	float mTargetWidescreenWidth = 800.0f;

	// Active wide backdrop bounds in board-local logical space (default [-220, 1180] = 1400px)
	int mBackdropLeft = -220;
	int mBackdropWidth = 1400;

	// Main scene destination rect on the physical screen (top-left origin, in physical pixels)
	Rect mMainViewportPhys = Rect(0, 0, 800, 600);

	// Same destination rect in SDL window point coordinates (top-left origin)
	Rect mMainViewportWindow = Rect(0, 0, 800, 600);

	// Raw safe area rect from SDL_GetWindowSafeArea (in window coordinates)
	Rect mSafeAreaWindow = Rect(0, 0, 800, 600);

	// Safe area insets & safe rectangle mapped into game logical coordinates
	SafeAreaInsets mSafeArea;
};

// Recompute display metrics from window/pixel sizes, SDL safe area, and active scene mode.
// Returns true if any layout-affecting field changed.
bool UpdateDisplayMetrics(
	int thePhysicalWidth,
	int thePhysicalHeight,
	int theWindowWidth,
	int theWindowHeight,
	const Rect& theSafeAreaWindow,
	bool theWantsWidescreen,
	int theBackdropLeft,
	int theBackdropWidth,
	bool theEnableImmersiveFullscreen);

// Public query utilities (designed for reuse by UI, touch gestures, and overlays)
const DisplayMetrics& GetDisplayMetrics();
bool IsWidescreenBattleMode();
bool IsImmersiveFullscreenEnabled();
SafeAreaInsets GetSafeAreaInsets();
Rect GetSafeAreaLogicalRect();

// Screen physical pixels <-> Game logical coordinates
void PhysicalPixelToLogical(float thePhysX, float thePhysY, float& theLogicalX, float& theLogicalY);
void LogicalToPhysicalPixel(float theLogicalX, float theLogicalY, float& thePhysX, float& thePhysY);

// SDL window points (touch/mouse events) <-> Game logical coordinates
void WindowPointToLogical(float theWinX, float theWinY, float& theLogicalX, float& theLogicalY);
void LogicalToWindowPoint(float theLogicalX, float theLogicalY, float& theWinX, float& theWinY);

// Horizontal board pan limits [minBoardX, maxBoardX] keeping the visible logical viewport
// strictly inside the wide backdrop [mBackdropLeft, mBackdropLeft + mBackdropWidth] (0..1400).
void GetBoardPanBounds(int& theMinBoardX, int& theMaxBoardX);
int ClampBoardPanX(int theBoardX);

// Top-bar SeedBank scale budget accounting for right-side Menu + YXmod + FreeCamera quick button
float GetSeedBankScale(int theNumPackets, bool theHasShovel = true);

} // namespace Sexy

#endif // __DISPLAYLAYOUT_H__
