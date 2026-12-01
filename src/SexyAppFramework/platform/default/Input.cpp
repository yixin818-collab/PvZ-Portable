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

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <deque>

#include "SexyAppBase.h"
#include "graphics/DisplayLayout.h"
#include "graphics/GLInterface.h"
#include "graphics/GLImage.h"
#include "widget/WidgetManager.h"
#include "misc/KeyCodes.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>

EM_JS(void, WasmStartSoftKeyboard, (), {
	var input = document.getElementById('pvz-soft-keyboard');
	if (!input) return;

	if (!Module.wasmSoftKeyboardState) {
		var state = {
			active: false,
			pendingChars: [],
			pendingKeys: [],
			lastValue: ""
		};

		function syncInputValue() {
			if (!state.active) return;

			var nextValue = input.value || "";
			var lastChars = Array.from(state.lastValue); // diff by code point: one backspace deletes one code point
			var nextChars = Array.from(nextValue);
			var prefixLen = 0;
			while (prefixLen < lastChars.length && prefixLen < nextChars.length
				&& lastChars[prefixLen] === nextChars[prefixLen]) {
				prefixLen++;
			}

			for (var i = lastChars.length; i > prefixLen; --i) {
				state.pendingKeys.push(8);
			}

			for (const ch of nextChars.slice(prefixLen)) {
				var charCode = ch.codePointAt(0);
				if (charCode > 0 && charCode <= 0x7f) {
					state.pendingChars.push(charCode);
				} else if (charCode > 0x7f) {
					var bytes = new TextEncoder().encode(ch);
					for (var k = 0; k < bytes.length; ++k) {
						state.pendingChars.push(bytes[k]);
					}
				}
			}

			state.lastValue = nextValue;
		}

		input.addEventListener('input', syncInputValue);
		input.addEventListener('keydown', function(event) {
			if (!state.active) return;

			switch (event.key) {
				case 'Enter':
					state.pendingKeys.push(13);
					event.preventDefault();
					break;
				case 'Escape':
					state.pendingKeys.push(27);
					event.preventDefault();
					break;
				case 'Tab':
					state.pendingKeys.push(9);
					event.preventDefault();
					break;
				case 'Delete':
					state.pendingKeys.push(46);
					event.preventDefault();
					break;
				case 'ArrowLeft':
					state.pendingKeys.push(37);
					event.preventDefault();
					break;
				case 'ArrowRight':
					state.pendingKeys.push(39);
					event.preventDefault();
					break;
				case 'Home':
					state.pendingKeys.push(36);
					event.preventDefault();
					break;
				case 'End':
					state.pendingKeys.push(35);
					event.preventDefault();
					break;
			}
		});

		Module.wasmSoftKeyboardState = state;
	}

	var state = Module.wasmSoftKeyboardState;
	state.active = true;
	state.pendingChars.length = 0;
	state.pendingKeys.length = 0;
	state.lastValue = "";
	input.value = "";
	if (typeof input.focus === 'function') {
		input.focus();
	}
	if (typeof input.setSelectionRange === 'function') {
		input.setSelectionRange(0, 0);
	}
});

EM_JS(void, WasmStopSoftKeyboard, (), {
	var input = document.getElementById('pvz-soft-keyboard');
	var state = Module.wasmSoftKeyboardState;
	if (state) {
		state.active = false;
		state.pendingChars.length = 0;
		state.pendingKeys.length = 0;
		state.lastValue = "";
	}
	if (input) {
		input.value = "";
		if (typeof input.blur === 'function') {
			input.blur();
		}
	}
	if (Module.canvas && typeof Module.canvas.focus === 'function') {
		Module.canvas.focus();
	}
});

EM_JS(int, WasmPopSoftKeyboardChar, (), {
	var state = Module.wasmSoftKeyboardState;
	if (!state || state.pendingChars.length === 0) return 0;
	return state.pendingChars.shift();
});

EM_JS(int, WasmPopSoftKeyboardKey, (), {
	var state = Module.wasmSoftKeyboardState;
	if (!state || state.pendingKeys.length === 0) return 0;
	return state.pendingKeys.shift();
});

EM_JS(int, WasmHasSoftKeyboardEvents, (), {
	var state = Module.wasmSoftKeyboardState;
	if (!state) return 0;
	return (state.pendingChars.length + state.pendingKeys.length) > 0 ? 1 : 0;
});
#endif

using namespace Sexy;

static void RemapWindowEventCoords(SexyAppBase* theApp, float theWinX, float theWinY, int& theOutX, int& theOutY)
{
	if (Sexy::IsImmersiveFullscreenEnabled())
	{
		float aLogicalX = 0.0f;
		float aLogicalY = 0.0f;
		Sexy::WindowPointToLogical(theWinX, theWinY, aLogicalX, aLogicalY);
		theOutX = static_cast<int>(std::lround(aLogicalX));
		theOutY = static_cast<int>(std::lround(aLogicalY));
		return;
	}

	theOutX = static_cast<int>(theWinX);
	theOutY = static_cast<int>(theWinY);
	theApp->mWidgetManager->RemapMouse(theOutX, theOutY);
}

#if PVZP_TARGET_IOS
static void RemapFingerEventCoordsF(SexyAppBase* theApp, float theNormX, float theNormY, float& theOutX, float& theOutY)
{
	int aWinW = 0;
	int aWinH = 0;
	if (Sexy::IsImmersiveFullscreenEnabled())
	{
		const DisplayMetrics& aMetrics = Sexy::GetDisplayMetrics();
		aWinW = aMetrics.mWindowWidth;
		aWinH = aMetrics.mWindowHeight;
	}
	if ((aWinW <= 0 || aWinH <= 0) && theApp->mWindow)
	{
		SDL_GetWindowSize(theApp->mWindow.get(), &aWinW, &aWinH);
	}

	const float aWinX = theNormX * static_cast<float>(std::max(aWinW, 1));
	const float aWinY = theNormY * static_cast<float>(std::max(aWinH, 1));
	if (Sexy::IsImmersiveFullscreenEnabled())
	{
		Sexy::WindowPointToLogical(aWinX, aWinY, theOutX, theOutY);
		return;
	}

	int aIntX = static_cast<int>(aWinX);
	int aIntY = static_cast<int>(aWinY);
	theApp->mWidgetManager->RemapMouse(aIntX, aIntY);
	theOutX = static_cast<float>(aIntX);
	theOutY = static_cast<float>(aIntY);
}

static void RemapFingerEventCoords(SexyAppBase* theApp, float theNormX, float theNormY, int& theOutX, int& theOutY)
{
	float aLogX = 0.0f;
	float aLogY = 0.0f;
	RemapFingerEventCoordsF(theApp, theNormX, theNormY, aLogX, aLogY);
	theOutX = static_cast<int>(std::lround(aLogX));
	theOutY = static_cast<int>(std::lround(aLogY));
}
#endif

namespace
{
	enum class QueuedPointerKind
	{
		DOWN,
		MOVE,
		UP
	};

	struct QueuedPointerEvent
	{
		QueuedPointerKind mKind = QueuedPointerKind::MOVE;
		int mX = 0;
		int mY = 0;
		int mBtn = 1;
		bool mIsTouch = false;
	};

	std::deque<QueuedPointerEvent> gPendingPointerEvents;
	bool gHoldUntilNextLogicTick = false;
	uint32_t gLastDownUpdateCount = 0;
	uint64_t gLastDownTimeNS = 0;

#if PVZP_TARGET_IOS
	bool gHasActiveFinger = false;
	SDL_FingerID gActiveFingerId = 0;
	int gLastActiveFingerX = 0;
	int gLastActiveFingerY = 0;
	float gPrimaryFingerX = 0.0f;
	float gPrimaryFingerY = 0.0f;

	bool gHasSecondaryFinger = false;
	SDL_FingerID gSecondaryFingerId = 0;
	float gSecondaryFingerX = 0.0f;
	float gSecondaryFingerY = 0.0f;

	bool gTwoFingerPinchActive = false;
	bool gSuppressSingleUntilAllUp = false;
	uint64_t gTwoFingerStartTimeNS = 0;
	float gTwoFingerStartX0 = 0.0f;
	float gTwoFingerStartY0 = 0.0f;
	float gTwoFingerStartX1 = 0.0f;
	float gTwoFingerStartY1 = 0.0f;
	float gTwoFingerMaxMove = 0.0f;
	bool gCurrentGestureWasTwoFingerTap = false;
	bool gHasPrevTwoFingerTap = false;
	uint64_t gPrevTwoFingerTapTimeNS = 0;

	void ComputeTwoFingerPinchMetrics(float& outMidX, float& outMidY, float& outDist)
	{
		outMidX = (gPrimaryFingerX + gSecondaryFingerX) * 0.5f;
		outMidY = (gPrimaryFingerY + gSecondaryFingerY) * 0.5f;
		const float aDx = gSecondaryFingerX - gPrimaryFingerX;
		const float aDy = gSecondaryFingerY - gPrimaryFingerY;
		outDist = std::hypot(aDx, aDy);
	}
#endif

	bool CanFlushDeferredPointerEvents(SexyAppBase* theApp)
	{
		if (!gHoldUntilNextLogicTick)
			return true;

		// Ensure Down has been observed by at least one 100Hz logic tick (with a 15ms/paused safety valve).
		const uint64_t aNowNS = SDL_GetTicksNS();
		if (theApp->mUpdateCount != gLastDownUpdateCount ||
			theApp->mPaused ||
			(aNowNS >= gLastDownTimeNS && (aNowNS - gLastDownTimeNS) >= 15000000ULL))
		{
			gHoldUntilNextLogicTick = false;
			return true;
		}
		return false;
	}

	void DispatchPointerEventNow(SexyAppBase* theApp, const QueuedPointerEvent& theEv)
	{
		if (!theApp->mMouseIn)
			theApp->mMouseIn = true;

		theApp->mIsTouchInput = theEv.mIsTouch;
		theApp->mLastUserInputTick = theApp->mLastTimerTime;

		switch (theEv.mKind)
		{
			case QueuedPointerKind::MOVE:
				theApp->mWidgetManager->MouseMove(theEv.mX, theEv.mY);
				break;

			case QueuedPointerKind::DOWN:
				theApp->mWidgetManager->MouseMove(theEv.mX, theEv.mY);
				theApp->mWidgetManager->MouseDown(theEv.mX, theEv.mY, theEv.mBtn);
				gHoldUntilNextLogicTick = true;
				gLastDownUpdateCount = theApp->mUpdateCount;
				gLastDownTimeNS = SDL_GetTicksNS();
				break;

			case QueuedPointerKind::UP:
				// Do not invoke MouseMove before MouseUp: when mDownButtons != 0, MouseMove routes to MouseDrag
				// and could spuriously cross the drag deadzone on finger lift.
				theApp->mWidgetManager->MouseUp(theEv.mX, theEv.mY, theEv.mBtn);
				break;
		}
	}

	// Returns true if ProcessDeferredMessages should yield immediately so UPDATESTATE_PROCESS_1 runs a logic tick.
	bool EnqueueOrDispatchPointerEvent(SexyAppBase* theApp, const QueuedPointerEvent& theEv)
	{
		if (!gPendingPointerEvents.empty())
		{
			gPendingPointerEvents.push_back(theEv);
			return !CanFlushDeferredPointerEvents(theApp);
		}

		if (theEv.mKind == QueuedPointerKind::UP && !CanFlushDeferredPointerEvents(theApp))
		{
			gPendingPointerEvents.push_back(theEv);
			return true;
		}

		DispatchPointerEventNow(theApp, theEv);
		return (theEv.mKind == QueuedPointerKind::DOWN);
	}
}

// Map SDL_Keycode to internal KeyCode (Windows VK-compatible).
static KeyCode SDLKeyToKeyCode(SDL_Keycode theSDLKey)
{
	if (theSDLKey >= SDLK_A && theSDLKey <= SDLK_Z)
		return static_cast<KeyCode>(theSDLKey - SDLK_A + 'A');

	if (theSDLKey >= SDLK_0 && theSDLKey <= SDLK_9)
		return static_cast<KeyCode>(theSDLKey);

	switch (theSDLKey)
	{
		case SDLK_BACKSPACE:    return KEYCODE_BACK;
		case SDLK_TAB:          return KEYCODE_TAB;
		case SDLK_CLEAR:        return KEYCODE_CLEAR;
		case SDLK_RETURN:       return KEYCODE_RETURN;
		case SDLK_AC_BACK:
		case SDLK_ESCAPE:       return KEYCODE_ESCAPE;
		case SDLK_SPACE:        return KEYCODE_SPACE;
		case SDLK_DELETE:       return KEYCODE_DELETE;

		case SDLK_LEFT:         return KEYCODE_LEFT;
		case SDLK_UP:           return KEYCODE_UP;
		case SDLK_RIGHT:        return KEYCODE_RIGHT;
		case SDLK_DOWN:         return KEYCODE_DOWN;

		case SDLK_INSERT:       return KEYCODE_INSERT;
		case SDLK_HOME:         return KEYCODE_HOME;
		case SDLK_END:          return KEYCODE_END;
		case SDLK_PAGEUP:       return KEYCODE_PRIOR;
		case SDLK_PAGEDOWN:     return KEYCODE_NEXT;

		case SDLK_LSHIFT:
		case SDLK_RSHIFT:       return KEYCODE_SHIFT;
		case SDLK_LCTRL:
		case SDLK_RCTRL:        return KEYCODE_CONTROL;
		case SDLK_LALT:
		case SDLK_RALT:         return KEYCODE_MENU;
		case SDLK_PAUSE:        return KEYCODE_PAUSE;
		case SDLK_CAPSLOCK:     return KEYCODE_CAPITAL;
		case SDLK_NUMLOCKCLEAR: return KEYCODE_NUMLOCK;
		case SDLK_SCROLLLOCK:   return KEYCODE_SCROLL;

		case SDLK_KP_0:         return KEYCODE_NUMPAD0;
		case SDLK_KP_1:         return KEYCODE_NUMPAD1;
		case SDLK_KP_2:         return KEYCODE_NUMPAD2;
		case SDLK_KP_3:         return KEYCODE_NUMPAD3;
		case SDLK_KP_4:         return KEYCODE_NUMPAD4;
		case SDLK_KP_5:         return KEYCODE_NUMPAD5;
		case SDLK_KP_6:         return KEYCODE_NUMPAD6;
		case SDLK_KP_7:         return KEYCODE_NUMPAD7;
		case SDLK_KP_8:         return KEYCODE_NUMPAD8;
		case SDLK_KP_9:         return KEYCODE_NUMPAD9;
		case SDLK_KP_MULTIPLY:  return KEYCODE_MULTIPLY;
		case SDLK_KP_PLUS:      return KEYCODE_ADD;
		case SDLK_KP_MINUS:     return KEYCODE_SUBTRACT;
		case SDLK_KP_PERIOD:    return KEYCODE_DECIMAL;
		case SDLK_KP_DIVIDE:    return KEYCODE_DIVIDE;
		case SDLK_KP_ENTER:     return KEYCODE_RETURN;

		case SDLK_F1:           return KEYCODE_F1;
		case SDLK_F2:           return KEYCODE_F2;
		case SDLK_F3:           return KEYCODE_F3;
		case SDLK_F4:           return KEYCODE_F4;
		case SDLK_F5:           return KEYCODE_F5;
		case SDLK_F6:           return KEYCODE_F6;
		case SDLK_F7:           return KEYCODE_F7;
		case SDLK_F8:           return KEYCODE_F8;
		case SDLK_F9:           return KEYCODE_F9;
		case SDLK_F10:          return KEYCODE_F10;
		case SDLK_F11:          return KEYCODE_F11;
		case SDLK_F12:          return KEYCODE_F12;

		default:                return KEYCODE_UNKNOWN;
	}
}

// Synthesize a minimal ASCII char stream from keydown so legacy KeyChar hotkeys still work.
static bool SDLSynthesizeAsciiCharFromKeyDown(const SDL_KeyboardEvent& theEvent, char& theChar)
{
	theChar = 0;

	SDL_Keycode aSym = theEvent.key;
	SDL_Keymod aMods = theEvent.mod;
	const bool aHasCtrl = (aMods & SDL_KMOD_CTRL) != 0;
	const bool aHasAlt = (aMods & SDL_KMOD_ALT) != 0;
	const bool aHasGui = (aMods & SDL_KMOD_GUI) != 0;
	const bool aHasShift = (aMods & SDL_KMOD_SHIFT) != 0;
	const bool aTextInputActive = SDL_TextInputActive(gSexyAppBase->mWindow.get()); // printable chars arrive via SDL_EVENT_TEXT_INPUT then

	if (aHasAlt || aHasGui)
		return false;

	if (aSym >= SDLK_A && aSym <= SDLK_Z)
	{
		if (aHasCtrl)
		{
			theChar = static_cast<char>(aSym - SDLK_A + 1); // Ctrl+letter -> control code; SDL_EVENT_TEXT_INPUT is not guaranteed for Ctrl combos
			return true;
		}

		if (aTextInputActive)
			return false;

		theChar = static_cast<char>(aHasShift ? aSym - SDLK_A + 'A' : aSym);
		return true;
	}

	if (aHasCtrl || aTextInputActive)
		return false;

	switch (aSym)
	{
		case SDLK_KP_1: theChar = '1'; return true;
		case SDLK_KP_2: theChar = '2'; return true;
		case SDLK_KP_3: theChar = '3'; return true;
		case SDLK_KP_4: theChar = '4'; return true;
		case SDLK_KP_5: theChar = '5'; return true;
		case SDLK_KP_6: theChar = '6'; return true;
		case SDLK_KP_7: theChar = '7'; return true;
		case SDLK_KP_8: theChar = '8'; return true;
		case SDLK_KP_9: theChar = '9'; return true;
		case SDLK_KP_0: theChar = '0'; return true;
		case SDLK_KP_PLUS: theChar = '+'; return true;
		case SDLK_KP_MINUS: theChar = '-'; return true;
		case SDLK_KP_MULTIPLY: theChar = '*'; return true;
		case SDLK_KP_DIVIDE: theChar = '/'; return true;
		case SDLK_KP_PERIOD: theChar = '.'; return true;
		case SDLK_KP_EQUALS: theChar = '='; return true;
		case SDLK_1: theChar = aHasShift ? '!' : '1'; return true;
		case SDLK_2: theChar = aHasShift ? '@' : '2'; return true;
		case SDLK_3: theChar = aHasShift ? '#' : '3'; return true;
		case SDLK_4: theChar = aHasShift ? '$' : '4'; return true;
		case SDLK_5: theChar = aHasShift ? '%' : '5'; return true;
		case SDLK_6: theChar = aHasShift ? '^' : '6'; return true;
		case SDLK_7: theChar = aHasShift ? '&' : '7'; return true;
		case SDLK_8: theChar = aHasShift ? '*' : '8'; return true;
		case SDLK_9: theChar = aHasShift ? '(' : '9'; return true;
		case SDLK_0: theChar = aHasShift ? ')' : '0'; return true;
		case SDLK_MINUS: theChar = aHasShift ? '_' : '-'; return true;
		case SDLK_EQUALS: theChar = aHasShift ? '+' : '='; return true;
		case SDLK_LEFTBRACKET: theChar = aHasShift ? '{' : '['; return true;
		case SDLK_RIGHTBRACKET: theChar = aHasShift ? '}' : ']'; return true;
		case SDLK_BACKSLASH: theChar = aHasShift ? '|' : '\\'; return true;
		case SDLK_SEMICOLON: theChar = aHasShift ? ':' : ';'; return true;
		case SDLK_APOSTROPHE: theChar = aHasShift ? '"' : '\''; return true;
		case SDLK_COMMA: theChar = aHasShift ? '<' : ','; return true;
		case SDLK_PERIOD: theChar = aHasShift ? '>' : '.'; return true;
		case SDLK_SLASH: theChar = aHasShift ? '?' : '/'; return true;
		case SDLK_GRAVE: theChar = aHasShift ? '~' : '`'; return true;
		case SDLK_SPACE: theChar = ' '; return true;
		default: return false;
	}
}

void SexyAppBase::InitInput()
{
#if PVZP_TARGET_IOS
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
	SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
#endif
	SDL_Init(SDL_INIT_EVENTS);
}

static void RecordDemoMousePosition(SexyAppBase* theApp, int theX, int theY)
{
	// stream coords are unsigned 12-bit; wrap so out-of-bounds clicks stay out of bounds
	theX &= 4095;
	theY &= 4095;

	int aDiffX = theX - theApp->mLastDemoMouseX;
	int aDiffY = theY - theApp->mLastDemoMouseY;

	if ((abs(aDiffX) < 32) && (abs(aDiffY) < 32))
	{
		if ((aDiffX != 0) || (aDiffY != 0))
		{
			theApp->WriteDemoTimingBlock();
			theApp->mDemoBuffer.WriteNumBits(1, 1);
			theApp->mDemoBuffer.WriteNumBits(0, 1);
			theApp->mDemoBuffer.WriteNumBits(aDiffX, 6);
			theApp->mDemoBuffer.WriteNumBits(aDiffY, 6);
		}
	}
	else
	{
		theApp->WriteDemoTimingBlock();
		theApp->mDemoBuffer.WriteNumBits(0, 1);
		theApp->mDemoBuffer.WriteNumBits(DEMO_MOUSE_POSITION, 5);
		theApp->mDemoBuffer.WriteNumBits(theX, 12);
		theApp->mDemoBuffer.WriteNumBits(theY, 12);
	}

	theApp->mLastDemoMouseX = theX;
	theApp->mLastDemoMouseY = theY;
}

// Records input events into the demo stream, mirroring the formats read by ProcessDemo
static void RecordDemoEvent(SexyAppBase* theApp, const SDL_Event& theEvent)
{
	switch (theEvent.type)
	{
		case SDL_EVENT_WILL_ENTER_BACKGROUND:
		case SDL_EVENT_DID_ENTER_FOREGROUND:
			theApp->WriteDemoTimingBlock();
			theApp->mDemoBuffer.WriteNumBits(0, 1);
			theApp->mDemoBuffer.WriteNumBits(DEMO_SIZE, 5);
			theApp->mDemoBuffer.WriteBoolean(theEvent.type == SDL_EVENT_WILL_ENTER_BACKGROUND);
			break;

		case SDL_EVENT_WINDOW_MINIMIZED:
		case SDL_EVENT_WINDOW_RESTORED:
			theApp->WriteDemoTimingBlock();
			theApp->mDemoBuffer.WriteNumBits(0, 1);
			theApp->mDemoBuffer.WriteNumBits(DEMO_SIZE, 5);
			theApp->mDemoBuffer.WriteBoolean(theEvent.type == SDL_EVENT_WINDOW_MINIMIZED);
			break;

		case SDL_EVENT_WINDOW_FOCUS_GAINED:
		case SDL_EVENT_WINDOW_FOCUS_LOST:
			theApp->WriteDemoTimingBlock();
			theApp->mDemoBuffer.WriteNumBits(0, 1);
			theApp->mDemoBuffer.WriteNumBits(DEMO_ACTIVATE_APP, 5);
			theApp->mDemoBuffer.WriteNumBits(theEvent.type == SDL_EVENT_WINDOW_FOCUS_GAINED ? 1 : 0, 1);
			break;

		case SDL_EVENT_WINDOW_MOUSE_ENTER:
		case SDL_EVENT_WINDOW_MOUSE_LEAVE:
		{
			bool aMouseIn = theEvent.type == SDL_EVENT_WINDOW_MOUSE_ENTER;
			if (theApp->mMouseIn != aMouseIn)
			{
				theApp->WriteDemoTimingBlock();
				theApp->mDemoBuffer.WriteNumBits(0, 1);
				theApp->mDemoBuffer.WriteNumBits(aMouseIn ? DEMO_MOUSE_ENTER : DEMO_MOUSE_EXIT, 5);
			}
			break;
		}

		case SDL_EVENT_MOUSE_MOTION:
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
		{
			float aWinX = (theEvent.type == SDL_EVENT_MOUSE_MOTION) ? theEvent.motion.x : theEvent.button.x;
			float aWinY = (theEvent.type == SDL_EVENT_MOUSE_MOTION) ? theEvent.motion.y : theEvent.button.y;
			int x = 0, y = 0;
			RemapWindowEventCoords(theApp, aWinX, aWinY, x, y);

			RecordDemoMousePosition(theApp, x, y);

			if (theEvent.type != SDL_EVENT_MOUSE_MOTION)
			{
				bool down = theEvent.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
				int aBtnNum =
					(theEvent.button.button == SDL_BUTTON_LEFT) ? 1 :
					(theEvent.button.button == SDL_BUTTON_RIGHT) ? -1 :
					3;
				if (down && theEvent.button.clicks == 2)
					aBtnNum = (theEvent.button.button == SDL_BUTTON_LEFT) ? 2 : -2;

				theApp->WriteDemoTimingBlock();
				theApp->mDemoBuffer.WriteNumBits(1, 1);
				theApp->mDemoBuffer.WriteNumBits(1, 1);
				theApp->mDemoBuffer.WriteNumBits(down ? 1 : 0, 1);
				theApp->mDemoBuffer.WriteNumBits(aBtnNum, 3);
			}

			if (!theApp->mMouseIn)
			{
				theApp->WriteDemoTimingBlock();
				theApp->mDemoBuffer.WriteNumBits(0, 1);
				theApp->mDemoBuffer.WriteNumBits(DEMO_MOUSE_ENTER, 5);
			}
			break;
		}

		case SDL_EVENT_MOUSE_WHEEL:
			theApp->WriteDemoTimingBlock();
			theApp->mDemoBuffer.WriteNumBits(0, 1);
			theApp->mDemoBuffer.WriteNumBits(DEMO_MOUSE_WHEEL, 5);
			theApp->mDemoBuffer.WriteNumBits(std::clamp(theEvent.wheel.integer_y, -128, 127), 8);
			break;

		case SDL_EVENT_KEY_DOWN:
		{
			if (theApp->mAllowAltEnter &&
				!theEvent.key.repeat &&
				(theEvent.key.key == SDLK_RETURN || theEvent.key.key == SDLK_KP_ENTER) &&
				(theEvent.key.mod & SDL_KMOD_ALT))
				break; // screen-mode toggle, not delivered to the widget manager

			theApp->WriteDemoTimingBlock();
			theApp->mDemoBuffer.WriteNumBits(0, 1);
			theApp->mDemoBuffer.WriteNumBits(DEMO_KEY_DOWN, 5);
			theApp->mDemoBuffer.WriteNumBits(static_cast<int>(SDLKeyToKeyCode(theEvent.key.key)), 8);

			char aChar = 0;
			if (SDLSynthesizeAsciiCharFromKeyDown(theEvent.key, aChar))
			{
				theApp->WriteDemoTimingBlock();
				theApp->mDemoBuffer.WriteNumBits(0, 1);
				theApp->mDemoBuffer.WriteNumBits(DEMO_KEY_CHAR, 5);
				theApp->mDemoBuffer.WriteNumBits(0, 1);
				theApp->mDemoBuffer.WriteNumBits(aChar, 8);
			}
			break;
		}

		case SDL_EVENT_KEY_UP:
			theApp->WriteDemoTimingBlock();
			theApp->mDemoBuffer.WriteNumBits(0, 1);
			theApp->mDemoBuffer.WriteNumBits(DEMO_KEY_UP, 5);
			theApp->mDemoBuffer.WriteNumBits(static_cast<int>(SDLKeyToKeyCode(theEvent.key.key)), 8);
			break;

		case SDL_EVENT_TEXT_INPUT:
			if (theEvent.text.text[0] != 0) // delivered via KeyText, so record the whole UTF-8 string
			{
				theApp->WriteDemoTimingBlock();
				theApp->mDemoBuffer.WriteNumBits(0, 1);
				theApp->mDemoBuffer.WriteNumBits(DEMO_KEY_TEXT, 5);
				theApp->mDemoBuffer.WriteString(theEvent.text.text);
			}
			break;
	}
}

bool SexyAppBase::StartTextInput([[maybe_unused]] std::string& theInput)
{
	SDL_StartTextInput(mWindow.get());

#ifdef __EMSCRIPTEN__
	WasmStartSoftKeyboard();
#endif

	return false;
}

void SexyAppBase::StopTextInput()
{
	SDL_StopTextInput(mWindow.get());

#ifdef __EMSCRIPTEN__
	WasmStopSoftKeyboard();
#endif
}

void SexyAppBase::SetTextInputRect(const Rect& theRect)
{
	if (Sexy::IsImmersiveFullscreenEnabled())
	{
		float x1 = 0.0f, y1 = 0.0f, x2 = 0.0f, y2 = 0.0f;
		Sexy::LogicalToWindowPoint(static_cast<float>(theRect.mX), static_cast<float>(theRect.mY), x1, y1);
		Sexy::LogicalToWindowPoint(static_cast<float>(theRect.mX + theRect.mWidth), static_cast<float>(theRect.mY + theRect.mHeight), x2, y2);
		SDL_Rect aRect;
		aRect.x = static_cast<int>(std::lround(x1));
		aRect.y = static_cast<int>(std::lround(y1));
		aRect.w = std::max(0, static_cast<int>(std::lround(x2 - x1)));
		aRect.h = std::max(0, static_cast<int>(std::lround(y2 - y1)));
		SDL_SetTextInputArea(mWindow.get(), &aRect, 0);
		return;
	}

	const Rect& aLogical = mWidgetManager->mMouseDestRect;
	const Rect& aPresent = mWidgetManager->mMouseSourceRect; // presentation/window coordinates, inverse of RemapMouse
	if (aLogical.mWidth <= 0 || aLogical.mHeight <= 0)
		return;

	SDL_Rect aRect;
	aRect.x = (theRect.mX - aLogical.mX) * aPresent.mWidth / aLogical.mWidth + aPresent.mX;
	aRect.y = (theRect.mY - aLogical.mY) * aPresent.mHeight / aLogical.mHeight + aPresent.mY;
	aRect.w = theRect.mWidth * aPresent.mWidth / aLogical.mWidth;
	aRect.h = theRect.mHeight * aPresent.mHeight / aLogical.mHeight;
	SDL_SetTextInputArea(mWindow.get(), &aRect, 0);
}

bool SexyAppBase::ProcessDeferredMessages(bool singleMessage)
{
#ifdef __EMSCRIPTEN__
	if (!mPlayingDemoBuffer)
	{
		int aPendingKey = WasmPopSoftKeyboardKey();
		if (aPendingKey != 0)
		{
			if ((mRecordingDemoBuffer) && (!mShutdown))
			{
				WriteDemoTimingBlock();
				mDemoBuffer.WriteNumBits(0, 1);
				mDemoBuffer.WriteNumBits(DEMO_KEY_DOWN, 5);
				mDemoBuffer.WriteNumBits(aPendingKey, 8);
			}
			mLastUserInputTick = mLastTimerTime;
			mWidgetManager->KeyDown(static_cast<KeyCode>(aPendingKey));
			return WasmHasSoftKeyboardEvents() || SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
		}

		int aPendingChar = WasmPopSoftKeyboardChar();
		if (aPendingChar != 0)
		{
			std::string aPendingText;
			do
			{
				aPendingText += static_cast<char>(aPendingChar);
				aPendingChar = WasmPopSoftKeyboardChar();
			}
			while (aPendingChar != 0);

			if ((mRecordingDemoBuffer) && (!mShutdown))
			{
				WriteDemoTimingBlock();
				mDemoBuffer.WriteNumBits(0, 1);
				mDemoBuffer.WriteNumBits(DEMO_KEY_TEXT, 5);
				mDemoBuffer.WriteString(aPendingText);
			}
			mLastUserInputTick = mLastTimerTime;
			mWidgetManager->KeyText(aPendingText);
			return WasmHasSoftKeyboardEvents() || SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
		}
	}
	else
	{
		while (WasmPopSoftKeyboardKey() != 0) {} // discard queued soft-keyboard input during playback
		while (WasmPopSoftKeyboardChar() != 0) {}
	}
#endif

	if (!mPlayingDemoBuffer && !gPendingPointerEvents.empty())
	{
		if (!CanFlushDeferredPointerEvents(this))
		{
			// Yield back to UPDATESTATE_PROCESS_1 so at least one 100Hz logic tick observes the Down state.
			return false;
		}

		QueuedPointerEvent aNext = gPendingPointerEvents.front();
		gPendingPointerEvents.pop_front();
		DispatchPointerEventNow(this, aNext);
		if (aNext.mKind == QueuedPointerKind::DOWN)
		{
			return false;
		}
		return !gPendingPointerEvents.empty() || SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
	}

	SDL_Event event;
	if (SDL_PollEvent(&event))
	{
		if ((mRecordingDemoBuffer) && (!mShutdown))
			RecordDemoEvent(this, event);

		if (mPlayingDemoBuffer)
		{
			// Input is replayed from the demo stream; only window-management events are handled
			switch (event.type)
			{
				case SDL_EVENT_QUIT:
				case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
					CloseRequestAsync();
					break;

				case SDL_EVENT_WINDOW_RESIZED:
				case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
				case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
					mGLInterface->UpdateViewport();
					mWidgetManager->Resize(mScreenBounds, mGLInterface->mPresentationRect);
					mWidgetManager->MarkAllDirty();
					break;
			}

			return SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
		}

		bool aShouldYieldForLogicTick = false;

		switch(event.type)
		{
			case SDL_EVENT_QUIT:
			case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
				CloseRequestAsync();
				break;

			case SDL_EVENT_WILL_ENTER_BACKGROUND:
				mMinimized = true;
#if PVZP_TARGET_IOS
				if (gTwoFingerPinchActive)
				{
					gTwoFingerPinchActive = false;
					OnTouchPinchEnd();
				}
				if (gHasActiveFinger && !gSuppressSingleUntilAllUp)
				{
					EnqueueOrDispatchPointerEvent(this, QueuedPointerEvent{ QueuedPointerKind::UP, gLastActiveFingerX, gLastActiveFingerY, 1, true });
				}
				gHasActiveFinger = false;
				gHasSecondaryFinger = false;
				gSuppressSingleUntilAllUp = false;
				gCurrentGestureWasTwoFingerTap = false;
				gHasPrevTwoFingerTap = false;
#endif
				RehupFocus();
				break;

			case SDL_EVENT_DID_ENTER_FOREGROUND:
				mMinimized = false;
				RehupFocus();
				mWidgetManager->MarkAllDirty();
				break;

			case SDL_EVENT_WINDOW_RESIZED:
			case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
			case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
				mGLInterface->UpdateViewport();
				mWidgetManager->Resize(mScreenBounds, mGLInterface->mPresentationRect);
				mWidgetManager->MarkAllDirty();
				break;

			case SDL_EVENT_WINDOW_MINIMIZED:
				mMinimized = true;
				RehupFocus();
				break;

			case SDL_EVENT_WINDOW_RESTORED:
				mMinimized = false;
				RehupFocus();
				mWidgetManager->MarkAllDirty();
				break;

			case SDL_EVENT_WINDOW_FOCUS_GAINED:
			case SDL_EVENT_WINDOW_FOCUS_LOST:
				mActive = event.type == SDL_EVENT_WINDOW_FOCUS_GAINED;
#if PVZP_TARGET_IOS
				if (!mActive)
				{
					if (gTwoFingerPinchActive)
					{
						gTwoFingerPinchActive = false;
						OnTouchPinchEnd();
					}
					if (gHasActiveFinger && !gSuppressSingleUntilAllUp)
					{
						EnqueueOrDispatchPointerEvent(this, QueuedPointerEvent{ QueuedPointerKind::UP, gLastActiveFingerX, gLastActiveFingerY, 1, true });
					}
					gHasActiveFinger = false;
					gHasSecondaryFinger = false;
					gSuppressSingleUntilAllUp = false;
					gCurrentGestureWasTwoFingerTap = false;
					gHasPrevTwoFingerTap = false;
				}
#endif
				RehupFocus();
				break;

			case SDL_EVENT_WINDOW_MOUSE_ENTER:
				if (!mMouseIn)
				{
					float x, y;
					SDL_GetMouseState(&x, &y);
					int aX = 0, aY = 0;
					RemapWindowEventCoords(this, x, y, aX, aY);
					mMouseIn = true;
					mWidgetManager->MouseMove(aX, aY);
					EnforceCursor();
				}
				break;

			case SDL_EVENT_WINDOW_MOUSE_LEAVE:
				if (mMouseIn)
				{
					mWidgetManager->MouseExit(mWidgetManager->mLastMouseX, mWidgetManager->mLastMouseY);
					mMouseIn = false;
					EnforceCursor();
				}
				break;

			case SDL_EVENT_MOUSE_WHEEL:
			{
				mLastUserInputTick = mLastTimerTime;
				int aWheelX = 0;
				int aWheelY = 0;
				RemapWindowEventCoords(this, event.wheel.mouse_x, event.wheel.mouse_y, aWheelX, aWheelY);
				if (event.wheel.y != 0.0f && OnMouseWheelZoom(event.wheel.y, aWheelX, aWheelY))
					break;
				mWidgetManager->MouseWheel(event.wheel.integer_y);
				break;
			}

#if PVZP_TARGET_IOS
			case SDL_EVENT_FINGER_DOWN:
			{
				float fx = 0.0f, fy = 0.0f;
				RemapFingerEventCoordsF(this, event.tfinger.x, event.tfinger.y, fx, fy);
				const int x = static_cast<int>(std::lround(fx));
				const int y = static_cast<int>(std::lround(fy));

				if (!gHasActiveFinger)
				{
					gHasActiveFinger = true;
					gActiveFingerId = event.tfinger.fingerID;
					gPrimaryFingerX = fx;
					gPrimaryFingerY = fy;
					gLastActiveFingerX = x;
					gLastActiveFingerY = y;

					if (!gSuppressSingleUntilAllUp)
					{
						aShouldYieldForLogicTick = EnqueueOrDispatchPointerEvent(
							this, QueuedPointerEvent{ QueuedPointerKind::DOWN, x, y, 1, true });
					}
				}
				else if (!gHasSecondaryFinger && event.tfinger.fingerID != gActiveFingerId)
				{
					if (!CanHandleFreeCameraPinch())
						break; // Ignore secondary/palm touches outside free-camera battle mode

					gHasSecondaryFinger = true;
					gSecondaryFingerId = event.tfinger.fingerID;
					gSecondaryFingerX = fx;
					gSecondaryFingerY = fy;

					// Anti-misclick: immediately cancel any pending single-finger lawn touch/drag
					gPendingPointerEvents.clear();
					gHoldUntilNextLogicTick = false;
					if (!gSuppressSingleUntilAllUp)
					{
						OnCancelActiveSingleTouch();
						if (mWidgetManager != nullptr)
						{
							mWidgetManager->mDownButtons = 0;
							mWidgetManager->mLastDownWidget = nullptr;
						}
					}

					gTwoFingerPinchActive = true;
					gSuppressSingleUntilAllUp = true;
					gTwoFingerStartTimeNS = SDL_GetTicksNS();
					gTwoFingerStartX0 = gPrimaryFingerX;
					gTwoFingerStartY0 = gPrimaryFingerY;
					gTwoFingerStartX1 = gSecondaryFingerX;
					gTwoFingerStartY1 = gSecondaryFingerY;
					gTwoFingerMaxMove = 0.0f;
					gCurrentGestureWasTwoFingerTap = false;

					float aMidX = 0.0f, aMidY = 0.0f, aDist = 0.0f;
					ComputeTwoFingerPinchMetrics(aMidX, aMidY, aDist);
					OnTouchPinchBegin(aMidX, aMidY, aDist);
				}
				break;
			}

			case SDL_EVENT_FINGER_MOTION:
			{
				const bool aIsPrimary = gHasActiveFinger && (event.tfinger.fingerID == gActiveFingerId);
				const bool aIsSecondary = gHasSecondaryFinger && (event.tfinger.fingerID == gSecondaryFingerId);
				if (!aIsPrimary && !aIsSecondary)
					break;

				float fx = 0.0f, fy = 0.0f;
				RemapFingerEventCoordsF(this, event.tfinger.x, event.tfinger.y, fx, fy);

				if (aIsPrimary)
				{
					gPrimaryFingerX = fx;
					gPrimaryFingerY = fy;
					gLastActiveFingerX = static_cast<int>(std::lround(fx));
					gLastActiveFingerY = static_cast<int>(std::lround(fy));
				}
				else
				{
					gSecondaryFingerX = fx;
					gSecondaryFingerY = fy;
				}

				if (gTwoFingerPinchActive)
				{
					const float aMove0 = std::hypot(gPrimaryFingerX - gTwoFingerStartX0, gPrimaryFingerY - gTwoFingerStartY0);
					const float aMove1 = std::hypot(gSecondaryFingerX - gTwoFingerStartX1, gSecondaryFingerY - gTwoFingerStartY1);
					gTwoFingerMaxMove = std::max(gTwoFingerMaxMove, std::max(aMove0, aMove1));

					float aMidX = 0.0f, aMidY = 0.0f, aDist = 0.0f;
					ComputeTwoFingerPinchMetrics(aMidX, aMidY, aDist);
					OnTouchPinchUpdate(aMidX, aMidY, aDist);
					break;
				}

				if (gSuppressSingleUntilAllUp || !aIsPrimary)
					break;

				aShouldYieldForLogicTick = EnqueueOrDispatchPointerEvent(
					this, QueuedPointerEvent{ QueuedPointerKind::MOVE, gLastActiveFingerX, gLastActiveFingerY, 1, true });
				break;
			}

			case SDL_EVENT_FINGER_UP:
			case SDL_EVENT_FINGER_CANCELED:
			{
				const bool aIsPrimary = gHasActiveFinger && (event.tfinger.fingerID == gActiveFingerId);
				const bool aIsSecondary = gHasSecondaryFinger && (event.tfinger.fingerID == gSecondaryFingerId);
				if (!aIsPrimary && !aIsSecondary)
					break;

				float fx = 0.0f, fy = 0.0f;
				RemapFingerEventCoordsF(this, event.tfinger.x, event.tfinger.y, fx, fy);
				const int x = static_cast<int>(std::lround(fx));
				const int y = static_cast<int>(std::lround(fy));

				if (gTwoFingerPinchActive)
				{
					const uint64_t aNowNS = SDL_GetTicksNS();
					if (event.type == SDL_EVENT_FINGER_UP &&
						aNowNS >= gTwoFingerStartTimeNS &&
						(aNowNS - gTwoFingerStartTimeNS) <= 260000000ULL &&
						gTwoFingerMaxMove <= 14.0f)
					{
						gCurrentGestureWasTwoFingerTap = true;
					}

					gTwoFingerPinchActive = false;
					OnTouchPinchEnd();

					if (aIsPrimary)
					{
						// Promote remaining secondary finger to primary slot while keeping single-touch suppressed
						gActiveFingerId = gSecondaryFingerId;
						gPrimaryFingerX = gSecondaryFingerX;
						gPrimaryFingerY = gSecondaryFingerY;
						gHasSecondaryFinger = false;
					}
					else
					{
						gHasSecondaryFinger = false;
					}
					break;
				}

				if (aIsPrimary)
				{
					gHasActiveFinger = false;
					gLastActiveFingerX = x;
					gLastActiveFingerY = y;
				}
				else
				{
					gHasSecondaryFinger = false;
				}

				if (!gHasActiveFinger && !gHasSecondaryFinger)
				{
					if (gSuppressSingleUntilAllUp)
					{
						const uint64_t aNowNS = SDL_GetTicksNS();
						if (gCurrentGestureWasTwoFingerTap && event.type == SDL_EVENT_FINGER_UP)
						{
							if (gHasPrevTwoFingerTap &&
								aNowNS >= gPrevTwoFingerTapTimeNS &&
								(aNowNS - gPrevTwoFingerTapTimeNS) <= 300000000ULL)
							{
								gHasPrevTwoFingerTap = false;
								OnTouchTwoFingerDoubleTap();
							}
							else
							{
								gHasPrevTwoFingerTap = true;
								gPrevTwoFingerTapTimeNS = aNowNS;
							}
						}
						else
						{
							gHasPrevTwoFingerTap = false;
						}
						gSuppressSingleUntilAllUp = false;
						gCurrentGestureWasTwoFingerTap = false;
						break;
					}

					aShouldYieldForLogicTick = EnqueueOrDispatchPointerEvent(
						this, QueuedPointerEvent{ QueuedPointerKind::UP, x, y, 1, true });
				}
				break;
			}
#endif

			case SDL_EVENT_MOUSE_MOTION:
			{
#if PVZP_TARGET_IOS
				if (event.motion.which == SDL_TOUCH_MOUSEID)
					break;
#endif
				int x = 0, y = 0;
				RemapWindowEventCoords(this, event.motion.x, event.motion.y, x, y);
				aShouldYieldForLogicTick = EnqueueOrDispatchPointerEvent(
					this, QueuedPointerEvent{ QueuedPointerKind::MOVE, x, y, 1, event.motion.which == SDL_TOUCH_MOUSEID });
				break;
			}

			case SDL_EVENT_MOUSE_BUTTON_DOWN:
			{
#if PVZP_TARGET_IOS
				if (event.button.which == SDL_TOUCH_MOUSEID)
					break;
#endif
				int x = 0, y = 0;
				RemapWindowEventCoords(this, event.button.x, event.button.y, x, y);
				int btn =
					(event.button.button == SDL_BUTTON_LEFT) ? 1 :
					(event.button.button == SDL_BUTTON_RIGHT) ? -1 :
					3;
				if (event.button.button == SDL_BUTTON_MIDDLE)
				{
					if (event.button.clicks >= 2)
					{
						OnMiddleButtonDoubleClick();
						break;
					}
					btn = 3;
				}
				else if (event.button.clicks == 2)
				{
					btn = (event.button.button == SDL_BUTTON_LEFT) ? 2 : -2;
				}

				aShouldYieldForLogicTick = EnqueueOrDispatchPointerEvent(
					this, QueuedPointerEvent{ QueuedPointerKind::DOWN, x, y, btn, event.button.which == SDL_TOUCH_MOUSEID });
				break;
			}

			case SDL_EVENT_MOUSE_BUTTON_UP:
			{
#if PVZP_TARGET_IOS
				if (event.button.which == SDL_TOUCH_MOUSEID)
					break;
#endif
				int x = 0, y = 0;
				RemapWindowEventCoords(this, event.button.x, event.button.y, x, y);
				int btn =
					(event.button.button == SDL_BUTTON_LEFT) ? 1 :
					(event.button.button == SDL_BUTTON_RIGHT) ? -1 :
					3;

				aShouldYieldForLogicTick = EnqueueOrDispatchPointerEvent(
					this, QueuedPointerEvent{ QueuedPointerKind::UP, x, y, btn, event.button.which == SDL_TOUCH_MOUSEID });
				break;
			}

			case SDL_EVENT_KEY_DOWN:
			{
				mLastUserInputTick = mLastTimerTime;

				if (mAllowAltEnter &&
					!event.key.repeat &&
					(event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER) &&
					(event.key.mod & SDL_KMOD_ALT))
				{
					SwitchScreenMode(!mIsWindowed);
					break;
				}

#if !PVZP_TARGET_IOS
				if (!event.key.repeat && event.key.key == SDLK_F1 && OnToggleModMenuHotkey())
				{
					break;
				}
#endif

				mWidgetManager->KeyDown(SDLKeyToKeyCode(event.key.key));

				char aSynthesizedChar = 0;
				if (SDLSynthesizeAsciiCharFromKeyDown(event.key, aSynthesizedChar))
					mWidgetManager->KeyChar(aSynthesizedChar);

				break;
			}

			case SDL_EVENT_KEY_UP:
				mLastUserInputTick = mLastTimerTime;
				mWidgetManager->KeyUp(SDLKeyToKeyCode(event.key.key));
				break;

			case SDL_EVENT_TEXT_INPUT:
				mLastUserInputTick = mLastTimerTime;
				mWidgetManager->KeyText(std::string_view(event.text.text));
				break;
		}

		if (aShouldYieldForLogicTick)
		{
			return false;
		}
	}

	return !gPendingPointerEvents.empty() || SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
}
