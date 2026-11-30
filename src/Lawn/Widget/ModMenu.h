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
#include "misc/Rect.h"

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
	extern bool gUnlockAllModes;

	// Lightweight INI persistence in the app writable user directory (modmenu.ini)
	void Load();
	void Save();
}

class ModMenu : public Sexy::Widget
{
public:
	enum TabId
	{
		TAB_RESOURCES = 0,
		TAB_PLANTS = 1,
		TAB_BATTLE = 2,
		TAB_MISC = 3,
		TAB_COUNT = 4
	};

	enum ItemId
	{
		ITEM_NONE = -1,
		ITEM_FLOAT_BUTTON = 100,
		ITEM_CLOSE_BUTTON = 101,
		ITEM_TAB_BASE = 200, // 200..203

		// Resources
		ITEM_ADD_SUN = 300,
		ITEM_AUTO_COLLECT = 301,

		// Plants
		ITEM_NO_COOLDOWN = 400,
		ITEM_INVINCIBLE_PLANTS = 401,
		ITEM_FREE_PLANT = 402,
		ITEM_FAST_ATTACK = 403,

		// Battle
		ITEM_SPEED_CYCLE = 500,
		ITEM_KILL_ALL_ZOMBIES = 501,
		ITEM_FREEZE_ZOMBIES = 502,
		ITEM_RESTORE_MOWERS = 503,
		ITEM_INSTANT_WIN = 504,

		// Misc
		ITEM_HAPTICS = 600,
		ITEM_SHARPEN = 601,
		ITEM_UNLOCK_ALL = 602
	};

	struct MenuItem
	{
		int mId = ITEM_NONE;
		std::string mLabel;
		bool mIsToggle = false;
		bool mToggleState = false;
		bool mRequiresBoard = false;
		Sexy::Rect mRect;
	};

public:
	LawnApp* mApp = nullptr;
	bool mExpanded = false;
	bool mPausedBoardByModMenu = false;
	int mActiveTab = TAB_RESOURCES;
	int mPressedItemId = ITEM_NONE;

	Sexy::Rect mFloatButtonRect;
	Sexy::Rect mPanelRect;
	Sexy::Rect mCloseButtonRect;
	Sexy::Rect mTabRects[TAB_COUNT];
	std::vector<MenuItem> mItems;

public:
	explicit ModMenu(LawnApp* theApp);
	~ModMenu() override;

	void SyncLayoutAndZOrder();
	void SetExpanded(bool theExpanded);
	bool IsExpanded() const { return mExpanded; }

	void Draw(Sexy::Graphics* g) override;
	void MouseDown(int x, int y, int theClickCount) override;
	void MouseDrag(int x, int y) override;
	void MouseUp(int x, int y, int theClickCount) override;

private:
	void RebuildLayout();
	void RebuildItems();
	int HitTestItem(int x, int y) const;
	void ExecuteItem(int theItemId);
	bool HasAnyActiveCheat() const;
	void DrawStonePanel(Sexy::Graphics* g, const Sexy::Rect& theRect) const;
	void DrawToggleItem(Sexy::Graphics* g, const MenuItem& theItem, bool isPressed) const;
	void DrawActionItem(Sexy::Graphics* g, const MenuItem& theItem, bool isPressed) const;
};

#endif // __MODMENU_H__
