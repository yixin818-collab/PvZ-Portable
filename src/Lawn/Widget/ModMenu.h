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

#ifndef __MODMENU_H__
#define __MODMENU_H__

#include <string>
#include <vector>

#include "widget/Widget.h"
#include "platform/ios/IOSModMenu.h"

class LawnApp;

namespace ModMenuConfig
{
	// Gameplay & QoL toggle flags
	extern bool gAutoCollect;
	extern bool gNoCooldown;
	extern bool gInvinciblePlants;
	extern bool gFreeOverlapPlanting;
	extern bool gFastAttack;
	extern bool gFreezeZombies;
	extern bool gPauseNaturalSpawning;
	extern bool gShowZombieHealthBars;
	extern bool gShowDamageNumbers;
	extern bool gEnableFreeCamera;
	extern bool gUnlockAllModes;

	// Lightweight INI persistence in the app writable user directory (modmenu.ini)
	void Load();
	void Save();
}

// Cross-platform Mod Menu controller:
// - iOS (PVZP_TARGET_IOS): bridges to native UIKit Liquid Glass overlay (IOSModMenu) + stone buttons.
// - Desktop (Windows/macOS/Linux): renders an interactive PvZ tombstone Widget panel toggled via F1 or YXmod button.
class ModMenu : public Sexy::Widget
{
public:
	LawnApp* mApp = nullptr;
	bool mExpanded = false;
	bool mPausedBoardByModMenu = false;
	bool mNativeInitialized = false;

#if !PVZP_TARGET_IOS
	enum DesktopTab
	{
		TAB_RESOURCE = 0,
		TAB_PLANT,
		TAB_BATTLE,
		TAB_SANDBOX,
		TAB_SYSTEM,
		TAB_COUNT
	};

	struct DesktopControl
	{
		int mId = 0;
		Sexy::Rect mRect;
		bool mIsToggle = false;
		bool mIsSelected = false;
		bool mEnabled = true;
		int mAccent = 0; // 0 = default, 1 = green/active, 2 = gold, 3 = red
		std::string mLabel;
	};

	int mActiveTab = TAB_RESOURCE;
	int mSelectedSandboxZombie = 0;
	int mSelectedSandboxRow = 0; // 0 = Random, 1..6 = Row 1..6
	int mUnlockFeedbackTicks = 0;
	int mPressedItemId = 0;
	int mHoverX = -1;
	int mHoverY = -1;
	Sexy::Rect mFloatButtonRect;
	Sexy::Rect mPanelRect;
	Sexy::Rect mCloseButtonRect;
	Sexy::Rect mTabRects[TAB_COUNT];
	std::vector<DesktopControl> mControls;
#endif

public:
	explicit ModMenu(LawnApp* theApp);
	~ModMenu() override;

	void SyncLayoutAndZOrder();
	void SetExpanded(bool theExpanded);
	void ToggleFromHotkey();
	bool IsExpanded() const { return mExpanded; }

	void Draw(Sexy::Graphics* g) override;

#if !PVZP_TARGET_IOS
	void Update() override;
	void MouseMove(int x, int y) override;
	void MouseDrag(int x, int y) override;
	void MouseDown(int x, int y, int theClickCount) override;
	void MouseUp(int x, int y, int theClickCount) override;
	void MouseWheel(int theDelta) override;
	void KeyDown(Sexy::KeyCode theKey) override;
#endif

private:
	bool HasAnyActiveCheat() const;
	void HandleNativeExpandedChanged(bool theExpanded);
	void HandleNativeAction(IOSModMenu::ActionId theAction, int theIntValue, float theFloatValue);

#if !PVZP_TARGET_IOS
	void RebuildDesktopLayout();
	void RebuildDesktopControls();
	int HitTestDesktopItem(int x, int y) const;
	void ActivateDesktopItem(int theItemId);
	void DrawDesktopStonePanel(Sexy::Graphics* g, const Sexy::Rect& theRect) const;
#endif
};

#endif // __MODMENU_H__
