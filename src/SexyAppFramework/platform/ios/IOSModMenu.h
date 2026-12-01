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

#ifndef __IOSMODMENU_H__
#define __IOSMODMENU_H__

#include <SDL3/SDL.h>
#include <functional>
#include "graphics/DisplayLayout.h"

namespace IOSModMenu
{

enum class ActionId
{
	ADD_SUN = 0,
	SET_AUTO_COLLECT,
	SET_NO_COOLDOWN,
	SET_INVINCIBLE_PLANTS,
	SET_FREE_OVERLAP_PLANTING,
	SET_FAST_ATTACK,
	SET_SPEED_MULTIPLIER,
	SET_FREEZE_ZOMBIES,
	KILL_ALL_ZOMBIES,
	RESTORE_MOWERS,
	INSTANT_WIN,
	SET_HAPTICS,
	SET_SHARPEN,
	SET_SHOW_ZOMBIE_HEALTH_BARS,
	SET_SHOW_DAMAGE_NUMBERS,
	SET_UNLOCK_ALL,
	UNLOCK_ALL_SAVE,
	SANDBOX_SPAWN_ONE,
	SANDBOX_SPAWN_ALL_ROWS,
	SANDBOX_CLEAR_ZOMBIES,
	SET_PAUSE_NATURAL_SPAWNING,
	SET_ENABLE_FREE_CAMERA,
	RESET_FREE_CAMERA,
	RESET_AND_DISABLE_FREE_CAMERA
};

struct State
{
	bool mVisible = false;
	bool mHasMenuBtnRect = false;
	float mMenuBtnLeftWin = 0.0f;
	float mMenuBtnTopWin = 0.0f;
	float mMenuBtnRightWin = 0.0f;
	float mMenuBtnBottomWin = 0.0f;

	bool mHasActiveCheat = false;
	bool mCanUseBattleActions = false;

	bool mAutoCollect = false;
	bool mNoCooldown = false;
	bool mInvinciblePlants = false;
	bool mFreeOverlapPlanting = false;
	bool mFastAttack = false;
	bool mFreezeZombies = false;
	bool mPauseNaturalSpawning = false;
	bool mHaptics = true;
	bool mSharpen = true;
	bool mShowZombieHealthBars = true;
	bool mShowDamageNumbers = true;
	bool mEnableFreeCamera = true;
	bool mShowFreeCameraButton = false;
	bool mIsCameraZoomed = false;
	bool mUnlockAll = false;
	float mSpeedMultiplier = 1.0f;
};

using ActionCallback = std::function<void(ActionId theAction, int theIntValue, float theFloatValue)>;
using ExpandedCallback = std::function<void(bool theExpanded)>;

#if PVZP_TARGET_IOS

void Init(SDL_Window* theWindow, ActionCallback theActionCallback, ExpandedCallback theExpandedCallback);
void Shutdown();
void SyncState(const State& theState);
void SetExpanded(bool theExpanded);

#else

inline void Init(SDL_Window*, ActionCallback, ExpandedCallback) {}
inline void Shutdown() {}
inline void SyncState(const State&) {}
inline void SetExpanded(bool) {}

#endif

} // namespace IOSModMenu

#endif // __IOSMODMENU_H__
