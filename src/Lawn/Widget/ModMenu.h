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

// Controller bridging gameplay Mod features to the iOS native UIKit Liquid Glass overlay (YXmod).
// Old in-engine C++ button/panel rendering is disabled so there is no duplicate UI or touch interception.
class ModMenu : public Sexy::Widget
{
public:
	LawnApp* mApp = nullptr;
	bool mExpanded = false;
	bool mPausedBoardByModMenu = false;
	bool mNativeInitialized = false;

public:
	explicit ModMenu(LawnApp* theApp);
	~ModMenu() override;

	void SyncLayoutAndZOrder();
	void SetExpanded(bool theExpanded);
	bool IsExpanded() const { return mExpanded; }

	void Draw(Sexy::Graphics* g) override;

private:
	bool HasAnyActiveCheat() const;
	void HandleNativeExpandedChanged(bool theExpanded);
	void HandleNativeAction(IOSModMenu::ActionId theAction, int theIntValue, float theFloatValue);
};

#endif // __MODMENU_H__
