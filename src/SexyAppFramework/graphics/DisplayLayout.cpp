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

#include "graphics/DisplayLayout.h"

#include <algorithm>
#include <cmath>

namespace Sexy
{

bool gEnableSharpening = true;

static DisplayMetrics gDisplayMetrics;

static constexpr float kBaseLogicalWidth = 800.0f;
static constexpr float kBaseLogicalHeight = 600.0f;

static bool FloatChanged(float a, float b)
{
	return std::fabs(a - b) > 0.01f;
}

bool UpdateDisplayMetrics(
	int thePhysicalWidth,
	int thePhysicalHeight,
	int theWindowWidth,
	int theWindowHeight,
	const Rect& theSafeAreaWindow,
	bool theWantsWidescreen,
	int theBackdropLeft,
	int theBackdropWidth,
	bool theEnableImmersiveFullscreen)
{
	if (thePhysicalWidth <= 0 || thePhysicalHeight <= 0 || theWindowWidth <= 0 || theWindowHeight <= 0)
		return false;

	DisplayMetrics aNext;
	aNext.mPhysicalWidth = thePhysicalWidth;
	aNext.mPhysicalHeight = thePhysicalHeight;
	aNext.mWindowWidth = theWindowWidth;
	aNext.mWindowHeight = theWindowHeight;
	aNext.mPixelScaleX = static_cast<float>(thePhysicalWidth) / static_cast<float>(theWindowWidth);
	aNext.mPixelScaleY = static_cast<float>(thePhysicalHeight) / static_cast<float>(theWindowHeight);
	aNext.mImmersiveFullscreen = theEnableImmersiveFullscreen;
	aNext.mBackdropLeft = theBackdropLeft;
	aNext.mBackdropWidth = std::max(theBackdropWidth, static_cast<int>(kBaseLogicalWidth));
	aNext.mViewHeight = kBaseLogicalHeight;

	const float aMaxWideWidth = static_cast<float>(aNext.mBackdropWidth);
	const float aScreenAspect = static_cast<float>(thePhysicalWidth) / static_cast<float>(thePhysicalHeight);
	const float aAspectLogicalWidth = kBaseLogicalHeight * aScreenAspect;
	aNext.mTargetWidescreenWidth = std::clamp(aAspectLogicalWidth, kBaseLogicalWidth, aMaxWideWidth);

	// Activate true widescreen only when immersive fullscreen is enabled, the current scene has a wide backdrop,
	// and the display is actually wider than 4:3.
	aNext.mWidescreenActive = theEnableImmersiveFullscreen && theWantsWidescreen && (aNext.mTargetWidescreenWidth > kBaseLogicalWidth + 0.5f);

	int vx = 0;
	int vy = 0;
	int vw = thePhysicalWidth;
	int vh = thePhysicalHeight;

	if (aNext.mWidescreenActive)
	{
		aNext.mViewWidth = aNext.mTargetWidescreenWidth;

		// Center the 800px core playfield inside the widescreen logical width,
		// then strictly clamp to the backdrop extent [mBackdropLeft, mBackdropLeft + mBackdropWidth] (0..1400).
		const float aIdealLeft = -(aNext.mViewWidth - kBaseLogicalWidth) * 0.5f;
		const float aMinLeft = static_cast<float>(aNext.mBackdropLeft);
		const float aMaxLeft = static_cast<float>(aNext.mBackdropLeft + aNext.mBackdropWidth) - aNext.mViewWidth;
		aNext.mViewLeft = std::clamp(aIdealLeft, aMinLeft, std::max(aMinLeft, aMaxLeft));

		// Preserve exact aspect ratio (zero stretching). For all displays <= 1400:600 (2.333:1),
		// this fills 100% of the physical screen edge-to-edge.
		const float aTargetAspect = aNext.mViewWidth / aNext.mViewHeight;
		if (aScreenAspect > aTargetAspect + 0.0005f)
		{
			vw = std::clamp(static_cast<int>(std::lround(static_cast<float>(thePhysicalHeight) * aTargetAspect)), 1, thePhysicalWidth);
			vx = (thePhysicalWidth - vw) / 2;
		}
		else if (aScreenAspect < aTargetAspect - 0.0005f)
		{
			vh = std::clamp(static_cast<int>(std::lround(static_cast<float>(thePhysicalWidth) / aTargetAspect)), 1, thePhysicalHeight);
			vy = (thePhysicalHeight - vh) / 2;
		}
	}
	else
	{
		aNext.mViewLeft = 0.0f;
		aNext.mViewWidth = kBaseLogicalWidth;

		// Exact 4:3 aspect-preserving rect centered on screen (ambient blur fills the wings on iOS).
		if (thePhysicalWidth * 3 > thePhysicalHeight * 4)
		{
			vw = thePhysicalHeight * 4 / 3;
			vx = (thePhysicalWidth - vw) / 2;
		}
		else if (thePhysicalWidth * 3 < thePhysicalHeight * 4)
		{
			vh = thePhysicalWidth * 3 / 4;
			vy = (thePhysicalHeight - vh) / 2;
		}
	}

	aNext.mMainViewportPhys = Rect(vx, vy, std::max(vw, 1), std::max(vh, 1));
	aNext.mMainViewportWindow = Rect(
		static_cast<int>(std::lround(static_cast<float>(vx) * theWindowWidth / static_cast<float>(thePhysicalWidth))),
		static_cast<int>(std::lround(static_cast<float>(vy) * theWindowHeight / static_cast<float>(thePhysicalHeight))),
		std::max(1, static_cast<int>(std::lround(static_cast<float>(vw) * theWindowWidth / static_cast<float>(thePhysicalWidth)))),
		std::max(1, static_cast<int>(std::lround(static_cast<float>(vh) * theWindowHeight / static_cast<float>(thePhysicalHeight)))));

	// Sanitize and store safe area rect in window coordinates
	Rect aSafeWin = theSafeAreaWindow;
	if (aSafeWin.mWidth <= 0 || aSafeWin.mHeight <= 0)
	{
		aSafeWin = Rect(0, 0, theWindowWidth, theWindowHeight);
	}
	else
	{
		int aX1 = std::clamp(aSafeWin.mX, 0, theWindowWidth);
		int aY1 = std::clamp(aSafeWin.mY, 0, theWindowHeight);
		int aX2 = std::clamp(aSafeWin.mX + aSafeWin.mWidth, aX1, theWindowWidth);
		int aY2 = std::clamp(aSafeWin.mY + aSafeWin.mHeight, aY1, theWindowHeight);
		aSafeWin = Rect(aX1, aY1, std::max(1, aX2 - aX1), std::max(1, aY2 - aY1));
	}
	aNext.mSafeAreaWindow = aSafeWin;

	// Convert safe area window rectangle into game logical coordinates
	const float aMainWinX = static_cast<float>(aNext.mMainViewportWindow.mX);
	const float aMainWinY = static_cast<float>(aNext.mMainViewportWindow.mY);
	const float aMainWinW = static_cast<float>(aNext.mMainViewportWindow.mWidth);
	const float aMainWinH = static_cast<float>(aNext.mMainViewportWindow.mHeight);

	const float aViewRight = aNext.mViewLeft + aNext.mViewWidth;
	float aSafeLeft = aNext.mViewLeft + ((static_cast<float>(aSafeWin.mX) - aMainWinX) / aMainWinW) * aNext.mViewWidth;
	float aSafeRight = aNext.mViewLeft + ((static_cast<float>(aSafeWin.mX + aSafeWin.mWidth) - aMainWinX) / aMainWinW) * aNext.mViewWidth;
	float aSafeTop = ((static_cast<float>(aSafeWin.mY) - aMainWinY) / aMainWinH) * aNext.mViewHeight;
	float aSafeBottom = ((static_cast<float>(aSafeWin.mY + aSafeWin.mHeight) - aMainWinY) / aMainWinH) * aNext.mViewHeight;

	aSafeLeft = std::clamp(aSafeLeft, aNext.mViewLeft, aViewRight);
	aSafeRight = std::clamp(aSafeRight, aSafeLeft, aViewRight);
	aSafeTop = std::clamp(aSafeTop, 0.0f, aNext.mViewHeight);
	aSafeBottom = std::clamp(aSafeBottom, aSafeTop, aNext.mViewHeight);

	aNext.mSafeArea.mSafeX = aSafeLeft;
	aNext.mSafeArea.mSafeY = aSafeTop;
	aNext.mSafeArea.mSafeWidth = aSafeRight - aSafeLeft;
	aNext.mSafeArea.mSafeHeight = aSafeBottom - aSafeTop;
	aNext.mSafeArea.mLeft = std::max(0.0f, aSafeLeft - aNext.mViewLeft);
	aNext.mSafeArea.mRight = std::max(0.0f, aViewRight - aSafeRight);
	aNext.mSafeArea.mTop = std::max(0.0f, aSafeTop);
	aNext.mSafeArea.mBottom = std::max(0.0f, aNext.mViewHeight - aSafeBottom);

	const bool aChanged =
		gDisplayMetrics.mPhysicalWidth != aNext.mPhysicalWidth ||
		gDisplayMetrics.mPhysicalHeight != aNext.mPhysicalHeight ||
		gDisplayMetrics.mWindowWidth != aNext.mWindowWidth ||
		gDisplayMetrics.mWindowHeight != aNext.mWindowHeight ||
		gDisplayMetrics.mImmersiveFullscreen != aNext.mImmersiveFullscreen ||
		gDisplayMetrics.mWidescreenActive != aNext.mWidescreenActive ||
		FloatChanged(gDisplayMetrics.mViewLeft, aNext.mViewLeft) ||
		FloatChanged(gDisplayMetrics.mViewWidth, aNext.mViewWidth) ||
		FloatChanged(gDisplayMetrics.mViewHeight, aNext.mViewHeight) ||
		gDisplayMetrics.mMainViewportPhys != aNext.mMainViewportPhys ||
		gDisplayMetrics.mSafeAreaWindow != aNext.mSafeAreaWindow;

	gDisplayMetrics = aNext;
	return aChanged;
}

const DisplayMetrics& GetDisplayMetrics()
{
	return gDisplayMetrics;
}

bool IsWidescreenBattleMode()
{
	return gDisplayMetrics.mWidescreenActive;
}

bool IsImmersiveFullscreenEnabled()
{
	return gDisplayMetrics.mImmersiveFullscreen;
}

SafeAreaInsets GetSafeAreaInsets()
{
	return gDisplayMetrics.mSafeArea;
}

Rect GetSafeAreaLogicalRect()
{
	const SafeAreaInsets& s = gDisplayMetrics.mSafeArea;
	int aLeft = static_cast<int>(std::ceil(s.mSafeX));
	int aTop = static_cast<int>(std::ceil(s.mSafeY));
	int aRight = static_cast<int>(std::floor(s.mSafeX + s.mSafeWidth));
	int aBottom = static_cast<int>(std::floor(s.mSafeY + s.mSafeHeight));
	return Rect(aLeft, aTop, std::max(0, aRight - aLeft), std::max(0, aBottom - aTop));
}

void PhysicalPixelToLogical(float thePhysX, float thePhysY, float& theLogicalX, float& theLogicalY)
{
	const DisplayMetrics& m = gDisplayMetrics;
	const float aW = static_cast<float>(std::max(m.mMainViewportPhys.mWidth, 1));
	const float aH = static_cast<float>(std::max(m.mMainViewportPhys.mHeight, 1));
	const float aNormX = (thePhysX - static_cast<float>(m.mMainViewportPhys.mX)) / aW;
	const float aNormY = (thePhysY - static_cast<float>(m.mMainViewportPhys.mY)) / aH;
	theLogicalX = m.mViewLeft + aNormX * m.mViewWidth;
	theLogicalY = aNormY * m.mViewHeight;
}

void LogicalToPhysicalPixel(float theLogicalX, float theLogicalY, float& thePhysX, float& thePhysY)
{
	const DisplayMetrics& m = gDisplayMetrics;
	const float aViewW = std::max(m.mViewWidth, 1.0f);
	const float aViewH = std::max(m.mViewHeight, 1.0f);
	const float aNormX = (theLogicalX - m.mViewLeft) / aViewW;
	const float aNormY = theLogicalY / aViewH;
	thePhysX = static_cast<float>(m.mMainViewportPhys.mX) + aNormX * static_cast<float>(m.mMainViewportPhys.mWidth);
	thePhysY = static_cast<float>(m.mMainViewportPhys.mY) + aNormY * static_cast<float>(m.mMainViewportPhys.mHeight);
}

void WindowPointToLogical(float theWinX, float theWinY, float& theLogicalX, float& theLogicalY)
{
	const DisplayMetrics& m = gDisplayMetrics;
	const float aPhysX = theWinX * m.mPixelScaleX;
	const float aPhysY = theWinY * m.mPixelScaleY;
	PhysicalPixelToLogical(aPhysX, aPhysY, theLogicalX, theLogicalY);
}

void LogicalToWindowPoint(float theLogicalX, float theLogicalY, float& theWinX, float& theWinY)
{
	const DisplayMetrics& m = gDisplayMetrics;
	float aPhysX = 0.0f;
	float aPhysY = 0.0f;
	LogicalToPhysicalPixel(theLogicalX, theLogicalY, aPhysX, aPhysY);
	theWinX = (m.mPixelScaleX > 0.0f) ? (aPhysX / m.mPixelScaleX) : aPhysX;
	theWinY = (m.mPixelScaleY > 0.0f) ? (aPhysY / m.mPixelScaleY) : aPhysY;
}

void GetBoardPanBounds(int& theMinBoardX, int& theMaxBoardX)
{
	const DisplayMetrics& m = gDisplayMetrics;
	const float aBgLeft = static_cast<float>(m.mBackdropLeft);
	const float aBgRight = static_cast<float>(m.mBackdropLeft + m.mBackdropWidth);
	const float aViewLeft = m.mViewLeft;
	const float aViewRight = m.mViewLeft + m.mViewWidth;

	// Visible board-local range is [aViewLeft - boardX, aViewRight - boardX].
	// Require aViewLeft - boardX >= aBgLeft  =>  boardX <= aViewLeft - aBgLeft
	// Require aViewRight - boardX <= aBgRight => boardX >= aViewRight - aBgRight
	theMaxBoardX = static_cast<int>(std::floor(aViewLeft - aBgLeft));
	theMinBoardX = static_cast<int>(std::ceil(aViewRight - aBgRight));
	if (theMinBoardX > theMaxBoardX)
	{
		theMinBoardX = 0;
		theMaxBoardX = 0;
	}
}

int ClampBoardPanX(int theBoardX)
{
	if (!gDisplayMetrics.mWidescreenActive)
		return theBoardX;

	int aMinX = 0;
	int aMaxX = 0;
	GetBoardPanBounds(aMinX, aMaxX);
	return std::clamp(theBoardX, aMinX, aMaxX);
}

float GetSeedBankScale(int theNumPackets, bool theHasShovel)
{
	if (!gDisplayMetrics.mWidescreenActive)
		return 1.0f;

	const DisplayMetrics& m = gDisplayMetrics;
	const float aWinH = static_cast<float>(std::max(m.mWindowHeight, 1));
	const float aLogicalPerPt = m.mViewHeight / aWinH;

	const int aExtraWidth = (theNumPackets <= 6) ? 0 :
		(theNumPackets == 7) ? 60 :
		(theNumPackets == 8) ? 76 :
		(theNumPackets == 9) ? 112 : 153;
	const float aBaseLeftWidth = 446.0f + static_cast<float>(aExtraWidth) + (theHasShovel ? 70.0f : 0.0f);

	// Right-side reserved budget in 600p logical coordinates:
	// Menu button (113 + 6 margin) + YXmod (82pt + 8pt gap = 90pt) + FreeCamera button (58pt + 6pt gap = 64pt) + 12px buffer
	constexpr float kLeftMargin = 10.0f;
	constexpr float kMenuButtonLogical = 119.0f;
	constexpr float kYXModReservePt = 90.0f;
	constexpr float kFreeCamReservePt = 64.0f;
	constexpr float kSafetyBufferLogical = 12.0f;

	const float aRightReserved = kMenuButtonLogical + (kYXModReservePt + kFreeCamReservePt) * aLogicalPerPt + kSafetyBufferLogical;
	const float aAvailableWidth = m.mSafeArea.mSafeWidth - kLeftMargin - aRightReserved;
	if (aAvailableWidth <= 0.0f || aBaseLeftWidth <= 0.0f)
		return 1.0f;

	return std::clamp(aAvailableWidth / aBaseLeftWidth, 1.0f, 1.2f);
}

} // namespace Sexy
