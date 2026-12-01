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

#include "ModMenu.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>

#include "GameButton.h"
#include "GameSelector.h"
#include "ChallengeScreen.h"
#include "SeedChooserScreen.h"
#include "NewOptionsDialog.h"
#include "../Board.h"
#include "../Zombie.h"
#include "../LawnMower.h"
#include "../SeedPacket.h"
#include "../System/PlayerInfo.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../ConstEnums.h"
#include "../../GameConstants.h"
#include "FileSystem.h"
#include "SexyAppBase.h"
#include "graphics/DisplayLayout.h"
#include "graphics/Font.h"
#include "graphics/Graphics.h"
#include "platform/ios/IOSHaptics.h"
#include "widget/Checkbox.h"
#include "widget/WidgetManager.h"

using namespace Sexy;

namespace ModMenuConfig
{
	bool gAutoCollect = false;
	bool gNoCooldown = false;
	bool gInvinciblePlants = false;
	bool gFreeOverlapPlanting = false;
	bool gFastAttack = false;
	bool gFreezeZombies = false;
	bool gPauseNaturalSpawning = false;
	bool gShowZombieHealthBars = true;
	bool gShowDamageNumbers = true;
	bool gEnableFreeCamera = true;
	bool gUnlockAllModes = false;

	static std::string GetConfigFilePath()
	{
		return Sexy::GetAppDataPath("modmenu.ini");
	}

	static bool ParseBoolValue(const std::string& theValue, bool theDefault)
	{
		if (theValue == "1" || theValue == "true" || theValue == "TRUE" || theValue == "on" || theValue == "ON")
			return true;
		if (theValue == "0" || theValue == "false" || theValue == "FALSE" || theValue == "off" || theValue == "OFF")
			return false;
		return theDefault;
	}

	void Load()
	{
		std::ifstream aFile(GetConfigFilePath());
		if (!aFile.is_open())
			return;

		std::string aLine;
		while (std::getline(aFile, aLine))
		{
			if (!aLine.empty() && aLine.back() == '\r')
				aLine.pop_back();
			if (aLine.empty() || aLine[0] == '#' || aLine[0] == ';' || aLine[0] == '[')
				continue;

			size_t aEq = aLine.find('=');
			if (aEq == std::string::npos)
				continue;

			std::string aKey = aLine.substr(0, aEq);
			std::string aVal = aLine.substr(aEq + 1);

			if (aKey == "auto_collect")
				gAutoCollect = ParseBoolValue(aVal, gAutoCollect);
			else if (aKey == "haptics")
				gHapticsEnabled = ParseBoolValue(aVal, gHapticsEnabled);
			else if (aKey == "sharpen")
				Sexy::gEnableSharpening = ParseBoolValue(aVal, Sexy::gEnableSharpening);
			else if (aKey == "zombie_health_bars")
				gShowZombieHealthBars = ParseBoolValue(aVal, gShowZombieHealthBars);
			else if (aKey == "damage_numbers")
				gShowDamageNumbers = ParseBoolValue(aVal, gShowDamageNumbers);
			else if (aKey == "free_camera")
				gEnableFreeCamera = ParseBoolValue(aVal, gEnableFreeCamera);
			else if (aKey == "unlock_all")
				gUnlockAllModes = ParseBoolValue(aVal, gUnlockAllModes);
		}
	}

	void Save()
	{
		std::ofstream aFile(GetConfigFilePath(), std::ios::trunc);
		if (!aFile.is_open())
			return;

		aFile << "# PvZ-Portable Mod Menu Config\n";
		aFile << "auto_collect=" << (gAutoCollect ? 1 : 0) << "\n";
		aFile << "haptics=" << (gHapticsEnabled ? 1 : 0) << "\n";
		aFile << "sharpen=" << (Sexy::gEnableSharpening ? 1 : 0) << "\n";
		aFile << "zombie_health_bars=" << (gShowZombieHealthBars ? 1 : 0) << "\n";
		aFile << "damage_numbers=" << (gShowDamageNumbers ? 1 : 0) << "\n";
		aFile << "free_camera=" << (gEnableFreeCamera ? 1 : 0) << "\n";
		aFile << "unlock_all=" << (gUnlockAllModes ? 1 : 0) << "\n";
	}
}

#if !PVZP_TARGET_IOS
namespace
{
	constexpr int kDesktopFloatBtnW = 84;
	constexpr int kDesktopFloatBtnH = 44;
	constexpr int kDesktopFloatMarginX = 10;
	constexpr int kDesktopFloatMarginBottom = 10;
	constexpr int kDialogHeaderOffset = 20;

	enum DesktopItemId
	{
		ITEM_NONE = 0,
		ITEM_FLOAT_BUTTON = 1,
		ITEM_CLOSE_BUTTON = 2,
		ITEM_TAB_BASE = 10,

		// Resource
		ITEM_ADD_SUN = 100,
		ITEM_AUTO_COLLECT,

		// Plant
		ITEM_NO_COOLDOWN = 200,
		ITEM_INVINCIBLE_PLANTS,
		ITEM_FREE_OVERLAP_PLANTING,
		ITEM_FAST_ATTACK,

		// Battle
		ITEM_SPEED_BASE = 300, // 300..303 -> 1x, 2x, 3x, 5x
		ITEM_FREEZE_ZOMBIES = 310,
		ITEM_KILL_ALL_ZOMBIES,
		ITEM_RESTORE_MOWERS,
		ITEM_INSTANT_WIN,

		// Sandbox
		ITEM_SANDBOX_ZOMBIE_BASE = 400, // 400..407
		ITEM_SANDBOX_ROW_BASE = 420,    // 420..426 -> Random, 1..6
		ITEM_SANDBOX_SPAWN_ONE = 440,
		ITEM_SANDBOX_SPAWN_ALL_ROWS,
		ITEM_SANDBOX_CLEAR_ZOMBIES,
		ITEM_PAUSE_NATURAL_SPAWNING,

		// System & Display
		ITEM_SHOW_ZOMBIE_HEALTH_BARS = 500,
		ITEM_SHOW_DAMAGE_NUMBERS,
		ITEM_ENABLE_FREE_CAMERA,
		ITEM_SHARPEN,
		ITEM_UNLOCK_ALL,
		ITEM_UNLOCK_ALL_SAVE
	};

	_Font* ResolveDesktopBodyFont()
	{
		if (Sexy::FONT_BRIANNETOD12 != nullptr) return Sexy::FONT_BRIANNETOD12;
		if (Sexy::FONT_CONTINUUMBOLD14 != nullptr) return Sexy::FONT_CONTINUUMBOLD14;
		if (Sexy::FONT_DWARVENTODCRAFT12 != nullptr) return Sexy::FONT_DWARVENTODCRAFT12;
		return Sexy::FONT_BRIANNETOD16;
	}

	_Font* ResolveDesktopTitleFont()
	{
		if (Sexy::FONT_DWARVENTODCRAFT18 != nullptr) return Sexy::FONT_DWARVENTODCRAFT18;
		if (Sexy::FONT_DWARVENTODCRAFT15 != nullptr) return Sexy::FONT_DWARVENTODCRAFT15;
		return ResolveDesktopBodyFont();
	}

	bool FontSupportsChinese(_Font* theFont)
	{
		return theFont != nullptr &&
			theFont->CharWidth(U'僵') > 0 &&
			theFont->CharWidth(U'视') > 0;
	}

	const char* PickLabel(bool isZh, const char* theZh, const char* theEn)
	{
		return isZh ? theZh : theEn;
	}

	int SpeedToDesktopIndex(float theSpeed)
	{
		if (theSpeed < 1.5f) return 0;
		if (theSpeed < 2.5f) return 1;
		if (theSpeed < 4.0f) return 2;
		return 3;
	}

	float DesktopIndexToSpeed(int theIndex)
	{
		switch (theIndex)
		{
		case 1: return 2.0f;
		case 2: return 3.0f;
		case 3: return 5.0f;
		default: return 1.0f;
		}
	}
}
#endif

ModMenu::ModMenu(LawnApp* theApp)
{
	mApp = theApp;
	mClip = false;
	mHasAlpha = true;

#if PVZP_TARGET_IOS
	// Disable legacy in-engine C++ widget rendering & hit-testing completely on iOS
	mVisible = false;
	mMouseVisible = false;
	Resize(0, 0, 0, 0);

	if (mApp)
	{
		IOSModMenu::Init(
			mApp->mWindow.get(),
			[this](IOSModMenu::ActionId theAction, int theIntValue, float theFloatValue)
			{
				HandleNativeAction(theAction, theIntValue, theFloatValue);
			},
			[this](bool theExpanded)
			{
				HandleNativeExpandedChanged(theExpanded);
			}
		);
		mNativeInitialized = true;
	}
#else
	mVisible = false;
	mMouseVisible = false;
	mPriority = 100;
	mDoFinger = true;
	RebuildDesktopLayout();
#endif
}

ModMenu::~ModMenu()
{
#if PVZP_TARGET_IOS
	if (mNativeInitialized)
	{
		IOSModMenu::Shutdown();
		mNativeInitialized = false;
	}
#endif

	if (mPausedBoardByModMenu && mApp && mApp->mBoard && !mApp->NeedPauseGame())
	{
		mApp->mBoard->Pause(false);
	}
	mPausedBoardByModMenu = false;
}

bool ModMenu::HasAnyActiveCheat() const
{
	return ModMenuConfig::gAutoCollect ||
		ModMenuConfig::gNoCooldown ||
		ModMenuConfig::gInvinciblePlants ||
		ModMenuConfig::gFreeOverlapPlanting ||
		ModMenuConfig::gFastAttack ||
		ModMenuConfig::gFreezeZombies ||
		ModMenuConfig::gPauseNaturalSpawning ||
		ModMenuConfig::gUnlockAllModes ||
		(gGameSpeedMultiplier > 1.05f);
}

void ModMenu::HandleNativeExpandedChanged(bool theExpanded)
{
	if (mExpanded == theExpanded)
		return;

	mExpanded = theExpanded;
	IOSHaptics::PlayLight();

	if (mExpanded)
	{
		if (mApp && mApp->mBoard && !mApp->mBoard->mPaused)
		{
			mApp->mBoard->Pause(true);
			mPausedBoardByModMenu = true;
		}
	}
	else
	{
		if (mPausedBoardByModMenu && mApp && mApp->mBoard && !mApp->NeedPauseGame())
		{
			mApp->mBoard->Pause(false);
		}
		mPausedBoardByModMenu = false;
	}
}

void ModMenu::SetExpanded(bool theExpanded)
{
	HandleNativeExpandedChanged(theExpanded);
#if PVZP_TARGET_IOS
	IOSModMenu::SetExpanded(theExpanded);
#else
	mPressedItemId = ITEM_NONE;
	RebuildDesktopLayout();
	if (mExpanded)
	{
		RebuildDesktopControls();
	}
	if (mApp && mApp->mWidgetManager)
	{
		mApp->mWidgetManager->BringToFront(this);
		if (mExpanded)
		{
			mApp->mWidgetManager->SetFocus(this);
		}
		else if (mApp->mBoard != nullptr)
		{
			mApp->mWidgetManager->SetFocus(mApp->mBoard);
		}
		mApp->mWidgetManager->MarkAllDirty();
	}
#endif
}

void ModMenu::ToggleFromHotkey()
{
#if !PVZP_TARGET_IOS
	if (mApp == nullptr || !mApp->mLoadingThreadCompleted)
		return;
	if (!mExpanded && (mApp->GetDialogCount() > 0 || mApp->mTitleScreen != nullptr))
		return;

	mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
	SetExpanded(!mExpanded);
#endif
}

void ModMenu::SyncLayoutAndZOrder()
{
	if (mApp == nullptr)
		return;

#if PVZP_TARGET_IOS
	// Ensure the legacy C++ widget never renders or intercepts touches
	if (mVisible)
		SetVisible(false);
	mMouseVisible = false;

	Board* aBoard = mApp->mBoard;
	if (aBoard == nullptr)
	{
		mPausedBoardByModMenu = false;
	}

	// Only display YXmod during an active match (playing or seed chooser intro) and not inside non-battle screens/dialogs
	const bool aInMatchScene = (aBoard != nullptr) &&
		(mApp->mGameScene == GameScenes::SCENE_PLAYING || mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO) &&
		(mApp->GetDialog(Dialogs::DIALOG_STORE) == nullptr) &&
		(mApp->GetDialog(Dialogs::DIALOG_ALMANAC) == nullptr);

	const bool aHideForModalDialog = (!mExpanded && mApp->GetDialogCount() > 0);
	const bool aMenuButtonAvailable = (aBoard != nullptr && aBoard->mMenuButton != nullptr && !aBoard->mMenuButton->mBtnNoDraw);
	const bool aShouldShow = mApp->mLoadingThreadCompleted && aInMatchScene && aMenuButtonAvailable && !aHideForModalDialog;

	if (!aShouldShow && mExpanded)
	{
		SetExpanded(false);
	}

	IOSModMenu::State aState;
	aState.mVisible = aShouldShow;
	aState.mHasActiveCheat = HasAnyActiveCheat();
	aState.mCanUseBattleActions = (aBoard != nullptr && mApp->mGameScene == GameScenes::SCENE_PLAYING);

	aState.mAutoCollect = ModMenuConfig::gAutoCollect;
	aState.mNoCooldown = ModMenuConfig::gNoCooldown;
	aState.mInvinciblePlants = ModMenuConfig::gInvinciblePlants;
	aState.mFreeOverlapPlanting = ModMenuConfig::gFreeOverlapPlanting;
	aState.mFastAttack = ModMenuConfig::gFastAttack;
	aState.mFreezeZombies = ModMenuConfig::gFreezeZombies;
	aState.mPauseNaturalSpawning = ModMenuConfig::gPauseNaturalSpawning;
	aState.mHaptics = gHapticsEnabled;
	aState.mSharpen = Sexy::gEnableSharpening;
	aState.mShowZombieHealthBars = ModMenuConfig::gShowZombieHealthBars;
	aState.mShowDamageNumbers = ModMenuConfig::gShowDamageNumbers;
	aState.mEnableFreeCamera = ModMenuConfig::gEnableFreeCamera;
	aState.mShowFreeCameraButton = aShouldShow && (aBoard != nullptr && mApp->mGameScene == GameScenes::SCENE_PLAYING);
	aState.mIsCameraZoomed = (aBoard != nullptr && aBoard->mCamZoom > 1.02f);
	aState.mUnlockAll = ModMenuConfig::gUnlockAllModes;
	aState.mSpeedMultiplier = gGameSpeedMultiplier;

	if (aShouldShow && aBoard && aBoard->mMenuButton)
	{
		const float aMenuLogX = static_cast<float>(aBoard->mX + aBoard->mMenuButton->mX);
		const float aMenuLogY = static_cast<float>(aBoard->mY + aBoard->mMenuButton->mY);
		const float aMenuLogW = static_cast<float>(aBoard->mMenuButton->mWidth);
		const float aMenuLogH = static_cast<float>(aBoard->mMenuButton->mHeight);

		Sexy::LogicalToWindowPoint(aMenuLogX, aMenuLogY, aState.mMenuBtnLeftWin, aState.mMenuBtnTopWin);
		Sexy::LogicalToWindowPoint(aMenuLogX + aMenuLogW, aMenuLogY + aMenuLogH, aState.mMenuBtnRightWin, aState.mMenuBtnBottomWin);
		aState.mHasMenuBtnRect = true;
	}

	IOSModMenu::SyncState(aState);
#else
	if (mApp->mBoard == nullptr)
	{
		mPausedBoardByModMenu = false;
	}

	const bool aResourcesReady = mApp->mLoadingThreadCompleted &&
		mApp->mTitleScreen == nullptr &&
		Sexy::IMAGE_DIALOG_TOPLEFT != nullptr &&
		Sexy::IMAGE_BUTTON_LEFT != nullptr &&
		Sexy::FONT_DWARVENTODCRAFT18GREENINSET != nullptr &&
		Sexy::FONT_DWARVENTODCRAFT18BRIGHTGREENINSET != nullptr &&
		ResolveDesktopBodyFont() != nullptr;

	const bool aHideForModalDialog = (!mExpanded && mApp->GetDialogCount() > 0);
	const bool aShouldShow = aResourcesReady && !aHideForModalDialog;

	if (!aShouldShow && mExpanded)
	{
		SetExpanded(false);
	}

	if (mVisible != aShouldShow)
	{
		SetVisible(aShouldShow);
	}
	mMouseVisible = aShouldShow;

	if (!aShouldShow)
		return;

	RebuildDesktopLayout();
	if (mExpanded)
	{
		RebuildDesktopControls();
	}

	if (mApp->mWidgetManager != nullptr && mParent == mApp->mWidgetManager.get())
	{
		mApp->mWidgetManager->BringToFront(this);
	}
#endif
}

void ModMenu::HandleNativeAction(IOSModMenu::ActionId theAction, int theIntValue, float theFloatValue)
{
	if (mApp == nullptr)
		return;

	Board* aBoard = mApp->mBoard;
	const bool aToggleOn = (theIntValue != 0);

	switch (theAction)
	{
	case IOSModMenu::ActionId::ADD_SUN:
		if (aBoard && mApp->mGameScene == GameScenes::SCENE_PLAYING)
		{
			aBoard->AddSunMoney(theIntValue > 0 ? theIntValue : 1000);
			mApp->PlaySample(Sexy::SOUND_POINTS);
			IOSHaptics::PlayLight();
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case IOSModMenu::ActionId::SET_AUTO_COLLECT:
		ModMenuConfig::gAutoCollect = aToggleOn;
		ModMenuConfig::Save();
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::SET_NO_COOLDOWN:
		ModMenuConfig::gNoCooldown = aToggleOn;
		if (ModMenuConfig::gNoCooldown && aBoard && aBoard->mSeedBank)
		{
			for (int i = 0; i < aBoard->mSeedBank->mNumPackets; ++i)
			{
				SeedPacket& aPacket = aBoard->mSeedBank->mSeedPackets[i];
				if (aPacket.mPacketType != SeedType::SEED_NONE && aPacket.mRefreshing)
				{
					aPacket.mRefreshing = false;
					aPacket.mActive = true;
					aPacket.mRefreshCounter = 0;
				}
			}
		}
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::SET_INVINCIBLE_PLANTS:
		ModMenuConfig::gInvinciblePlants = aToggleOn;
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::SET_FREE_OVERLAP_PLANTING:
		ModMenuConfig::gFreeOverlapPlanting = aToggleOn;
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::SET_FAST_ATTACK:
		ModMenuConfig::gFastAttack = aToggleOn;
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::SET_SPEED_MULTIPLIER:
		gGameSpeedMultiplier = std::clamp(theFloatValue, 1.0f, 5.0f);
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::SET_FREEZE_ZOMBIES:
		ModMenuConfig::gFreezeZombies = aToggleOn;
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::KILL_ALL_ZOMBIES:
		if (aBoard && mApp->mGameScene == GameScenes::SCENE_PLAYING)
		{
			for (Zombie* aZombie : aBoard->mZombies)
			{
				if (aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mMindControlled)
					continue;

				aZombie->TakeDamage(100000, 18U);
			}
			mApp->PlaySample(Sexy::SOUND_EXPLOSION);
			IOSHaptics::PlayMedium();
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case IOSModMenu::ActionId::RESTORE_MOWERS:
		if (aBoard && mApp->mGameScene == GameScenes::SCENE_PLAYING)
		{
			int aMaxRows = aBoard->StageHas6Rows() ? 6 : 5;
			for (int aRow = 0; aRow < aMaxRows; ++aRow)
			{
				if (aBoard->mPlantRow[aRow] == PlantRowType::PLANTROW_DIRT)
					continue;

				bool aHasRowMower = false;
				for (LawnMower* aMower : aBoard->mLawnMowers)
				{
					if (!aMower->mDead && aMower->mRow == aRow)
					{
						aHasRowMower = true;
						break;
					}
				}
				if (!aHasRowMower)
				{
					LawnMower* aNewMower = aBoard->mLawnMowers.DataArrayAlloc();
					aNewMower->LawnMowerInitialize(aRow);
					aNewMower->mVisible = true;
				}
			}
			mApp->PlaySample(Sexy::SOUND_CHIME);
			IOSHaptics::PlayMedium();
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case IOSModMenu::ActionId::INSTANT_WIN:
		if (aBoard && mApp->mGameScene == GameScenes::SCENE_PLAYING && aBoard->mBoardFadeOutCounter < 0)
		{
			mApp->PlaySample(Sexy::SOUND_CHIME);
			IOSHaptics::PlayMedium();
			SetExpanded(false);
			aBoard->FadeOutLevel();
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case IOSModMenu::ActionId::SET_HAPTICS:
		gHapticsEnabled = aToggleOn;
		mApp->RegistryWriteBoolean("HapticsEnabled", gHapticsEnabled);
		ModMenuConfig::Save();
		if (NewOptionsDialog* aOpts = static_cast<NewOptionsDialog*>(mApp->GetDialog(Dialogs::DIALOG_NEWOPTIONS)))
		{
			if (aOpts->mHapticsCheckbox)
			{
				aOpts->mHapticsCheckbox->SetChecked(gHapticsEnabled, false);
			}
		}
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		if (gHapticsEnabled)
		{
			IOSHaptics::PlayLight();
		}
		break;

	case IOSModMenu::ActionId::SET_SHARPEN:
		Sexy::gEnableSharpening = aToggleOn;
		ModMenuConfig::Save();
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::SET_SHOW_ZOMBIE_HEALTH_BARS:
		ModMenuConfig::gShowZombieHealthBars = aToggleOn;
		ModMenuConfig::Save();
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::SET_SHOW_DAMAGE_NUMBERS:
		ModMenuConfig::gShowDamageNumbers = aToggleOn;
		ModMenuConfig::Save();
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::SET_UNLOCK_ALL:
		ModMenuConfig::gUnlockAllModes = aToggleOn;
		ModMenuConfig::Save();
		if (mApp->mGameSelector)
		{
			mApp->mGameSelector->SyncProfile(false);
		}
		if (mApp->mChallengeScreen)
		{
			mApp->mChallengeScreen->UpdateButtons();
		}
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::UNLOCK_ALL_SAVE:
		if (mApp->mPlayerInfo != nullptr)
		{
			PlayerInfo* aInfo = mApp->mPlayerInfo;

			// 1. Adventure completed (unlocks all 40 base plants, Almanac, Shop, Mini-games, Puzzle, Survival)
			aInfo->mFinishedAdventure = std::max<uint32_t>(aInfo->mFinishedAdventure, 1);

			// 2. Dave's Shop: all 8 upgrade plants + Imitater, 10 seed slots, and permanent utility/garden items
			for (int aItem = static_cast<int>(StoreItem::STORE_ITEM_PLANT_GATLINGPEA);
				aItem <= static_cast<int>(StoreItem::STORE_ITEM_PLANT_IMITATER);
				++aItem)
			{
				aInfo->mPurchases[aItem] = 1;
			}
			aInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE] = std::max<uint32_t>(
				aInfo->mPurchases[StoreItem::STORE_ITEM_PACKET_UPGRADE], 4);
			aInfo->mPurchases[StoreItem::STORE_ITEM_POOL_CLEANER] = 1;
			aInfo->mPurchases[StoreItem::STORE_ITEM_ROOF_CLEANER] = 1;
			aInfo->mPurchases[StoreItem::STORE_ITEM_FIRSTAID] = 1;
			aInfo->mPurchases[StoreItem::STORE_ITEM_GOLD_WATERINGCAN] = 1;
			aInfo->mPurchases[StoreItem::STORE_ITEM_PHONOGRAPH] = 1;
			aInfo->mPurchases[StoreItem::STORE_ITEM_GARDENING_GLOVE] = 1;
			aInfo->mPurchases[StoreItem::STORE_ITEM_MUSHROOM_GARDEN] = 1;
			aInfo->mPurchases[StoreItem::STORE_ITEM_WHEEL_BARROW] = 1;
			aInfo->mPurchases[StoreItem::STORE_ITEM_STINKY_THE_SNAIL] = 1;
			aInfo->mPurchases[StoreItem::STORE_ITEM_AQUARIUM_GARDEN] = 1;
			aInfo->mPurchases[StoreItem::STORE_ITEM_TREE_OF_WISDOM] = 1;

			// 3. Mini-games / Puzzle / Survival modes all unlocked (preserving any higher existing records)
			aInfo->mHasUnlockedMinigames = 1;
			aInfo->mHasUnlockedPuzzleMode = 1;
			aInfo->mHasUnlockedSurvivalMode = 1;

			const int aFirstMode = static_cast<int>(GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1);
			const int aLastPlayableMode = static_cast<int>(GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_ENDLESS);
			for (int aMode = aFirstMode; aMode <= aLastPlayableMode; ++aMode)
			{
				const int aIdx = aMode - aFirstMode;
				if (aIdx < 0 || aIdx >= NUM_CHALLENGE_MODES || aIdx >= static_cast<int>(std::size(aInfo->mChallengeRecords)))
					continue;

				uint32_t aMinRecord = 1;
				if (aMode >= static_cast<int>(GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_1) &&
					aMode <= static_cast<int>(GameMode::GAMEMODE_SURVIVAL_NORMAL_STAGE_5))
				{
					aMinRecord = 5;
				}
				else if (aMode >= static_cast<int>(GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_1) &&
					aMode <= static_cast<int>(GameMode::GAMEMODE_SURVIVAL_HARD_STAGE_5))
				{
					aMinRecord = 10;
				}
				aInfo->mChallengeRecords[aIdx] = std::max<uint32_t>(aInfo->mChallengeRecords[aIdx], aMinRecord);
			}

			// 4. Max coins (displays as 999,990) & immediately persist to disk
			aInfo->mCoins = 99999;
			aInfo->SaveDetails();

			// Refresh active screens if currently visible
			if (mApp->mGameSelector)
			{
				mApp->mGameSelector->SyncProfile(false);
			}
			if (mApp->mChallengeScreen)
			{
				mApp->mChallengeScreen->UpdateButtons();
			}
			if (aBoard && mApp->mGameScene == GameScenes::SCENE_LEVEL_INTRO && aBoard->mSeedBank && !aBoard->HasConveyorBeltSeedBank())
			{
				aBoard->mSeedBank->UpdateWidth();
			}
			if (mApp->mSeedChooserScreen)
			{
				mApp->mSeedChooserScreen->MarkDirty();
			}

			mApp->PlaySample(Sexy::SOUND_CHIME);
			IOSHaptics::PlayMedium();
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case IOSModMenu::ActionId::SANDBOX_SPAWN_ONE:
	case IOSModMenu::ActionId::SANDBOX_SPAWN_ALL_ROWS:
	{
		if (aBoard && mApp->mGameScene == GameScenes::SCENE_PLAYING)
		{
			static constexpr ZombieType kSandboxPresets[] = {
				ZombieType::ZOMBIE_NORMAL,
				ZombieType::ZOMBIE_TRAFFIC_CONE,
				ZombieType::ZOMBIE_PAIL,
				ZombieType::ZOMBIE_DOOR,
				ZombieType::ZOMBIE_FOOTBALL,
				ZombieType::ZOMBIE_ZAMBONI,
				ZombieType::ZOMBIE_GARGANTUAR,
				ZombieType::ZOMBIE_REDEYE_GARGANTUAR
			};
			const int aPresetIdx = std::clamp(theIntValue, 0, static_cast<int>(std::size(kSandboxPresets)) - 1);
			const ZombieType aType = kSandboxPresets[aPresetIdx];

			if (theAction == IOSModMenu::ActionId::SANDBOX_SPAWN_ONE)
			{
				const int aRow = static_cast<int>(theFloatValue); // -1 = random, 0..5 = row 1..6
				aBoard->EnqueueSandboxCommand(Board::SandboxAction::SPAWN_ONE, aType, aRow);
			}
			else
			{
				aBoard->EnqueueSandboxCommand(Board::SandboxAction::SPAWN_ALL_ROWS, aType, -1);
			}
			mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
			IOSHaptics::PlayLight();
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;
	}

	case IOSModMenu::ActionId::SANDBOX_CLEAR_ZOMBIES:
		if (aBoard && mApp->mGameScene == GameScenes::SCENE_PLAYING)
		{
			aBoard->EnqueueSandboxCommand(Board::SandboxAction::CLEAR_ZOMBIES);
			mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
			IOSHaptics::PlayMedium();
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case IOSModMenu::ActionId::SET_PAUSE_NATURAL_SPAWNING:
		ModMenuConfig::gPauseNaturalSpawning = aToggleOn;
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::SET_ENABLE_FREE_CAMERA:
		ModMenuConfig::gEnableFreeCamera = aToggleOn;
		ModMenuConfig::Save();
		if (!ModMenuConfig::gEnableFreeCamera && aBoard != nullptr)
		{
			aBoard->RequestFreeCameraReset(true);
		}
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::RESET_FREE_CAMERA:
		if (aBoard != nullptr)
		{
			aBoard->RequestFreeCameraReset(false);
		}
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case IOSModMenu::ActionId::RESET_AND_DISABLE_FREE_CAMERA:
		ModMenuConfig::gEnableFreeCamera = false;
		ModMenuConfig::Save();
		if (aBoard != nullptr)
		{
			aBoard->RequestFreeCameraReset(true);
		}
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayMedium();
		break;
	}
}

#if PVZP_TARGET_IOS

void ModMenu::Draw(Sexy::Graphics* /*g*/)
{
	// Intentionally empty on iOS: rendered via native UIKit Liquid Glass overlay (IOSModMenu).
}

#else

void ModMenu::Update()
{
	Widget::Update();
	if (mUnlockFeedbackTicks > 0)
	{
		--mUnlockFeedbackTicks;
		if (mUnlockFeedbackTicks == 0 && mExpanded)
		{
			RebuildDesktopControls();
			MarkDirty();
		}
	}
}

void ModMenu::RebuildDesktopLayout()
{
	const DisplayMetrics& aMetrics = Sexy::GetDisplayMetrics();
	Rect aSafe = Sexy::GetSafeAreaLogicalRect();
	if (aSafe.mWidth <= 0 || aSafe.mHeight <= 0)
	{
		aSafe = Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	}

	const int aViewLeft = static_cast<int>(std::floor(aMetrics.mViewLeft));
	const int aViewWidth = std::max(BOARD_WIDTH, static_cast<int>(std::ceil(aMetrics.mViewWidth)));
	const int aViewHeight = std::max(BOARD_HEIGHT, static_cast<int>(std::ceil(aMetrics.mViewHeight)));

	const int aFloatX = aSafe.mX + kDesktopFloatMarginX;
	const int aFloatY = aSafe.mY + aSafe.mHeight - kDesktopFloatBtnH - kDesktopFloatMarginBottom;

	if (!mExpanded)
	{
		if (mX != aFloatX || mY != aFloatY || mWidth != kDesktopFloatBtnW || mHeight != kDesktopFloatBtnH)
		{
			Resize(aFloatX, aFloatY, kDesktopFloatBtnW, kDesktopFloatBtnH);
		}
		mFloatButtonRect = Rect(0, 0, kDesktopFloatBtnW, kDesktopFloatBtnH);
		return;
	}

	if (mX != aViewLeft || mY != 0 || mWidth != aViewWidth || mHeight != aViewHeight)
	{
		Resize(aViewLeft, 0, aViewWidth, aViewHeight);
	}

	mFloatButtonRect = Rect(aFloatX - mX, aFloatY - mY, kDesktopFloatBtnW, kDesktopFloatBtnH);

	int aPanelW = std::min(620, std::max(480, aSafe.mWidth - 28));
	int aPanelH = std::min(456, std::max(390, aSafe.mHeight - 24));

	if (Sexy::IMAGE_DIALOG_TOPLEFT && Sexy::IMAGE_DIALOG_TOPMIDDLE && Sexy::IMAGE_DIALOG_TOPRIGHT &&
		Sexy::IMAGE_DIALOG_CENTERLEFT && Sexy::IMAGE_DIALOG_BOTTOMLEFT)
	{
		const int aEdgeW = Sexy::IMAGE_DIALOG_TOPLEFT->mWidth + Sexy::IMAGE_DIALOG_TOPRIGHT->mWidth;
		const int aTileW = std::max(1, Sexy::IMAGE_DIALOG_TOPMIDDLE->mWidth);
		const int aRepeatX = std::max(1, (aPanelW - aEdgeW) / aTileW);
		aPanelW = aEdgeW + aRepeatX * aTileW;

		const int aEdgeH = Sexy::IMAGE_DIALOG_TOPLEFT->mHeight + Sexy::IMAGE_DIALOG_BOTTOMLEFT->mHeight + kDialogHeaderOffset;
		const int aTileH = std::max(1, Sexy::IMAGE_DIALOG_CENTERLEFT->mHeight);
		const int aRepeatY = std::max(1, (aPanelH - aEdgeH) / aTileH);
		aPanelH = aEdgeH + aRepeatY * aTileH;
	}

	const int aPanelX = (aSafe.mX - mX) + (aSafe.mWidth - aPanelW) / 2;
	const int aPanelY = (aSafe.mY - mY) + (aSafe.mHeight - aPanelH) / 2;
	mPanelRect = Rect(aPanelX, aPanelY, aPanelW, aPanelH);

	mCloseButtonRect = Rect(mPanelRect.mX + mPanelRect.mWidth - 62, mPanelRect.mY + 34, 34, 30);

	const int aPadX = 30;
	const int aTabGap = 4;
	const int aTabsY = mPanelRect.mY + 80;
	const int aTabsW = mPanelRect.mWidth - aPadX * 2;
	const int aTabW = (aTabsW - aTabGap * (TAB_COUNT - 1)) / TAB_COUNT;
	const int aTabH = 42;
	for (int i = 0; i < TAB_COUNT; ++i)
	{
		mTabRects[i] = Rect(mPanelRect.mX + aPadX + i * (aTabW + aTabGap), aTabsY, aTabW, aTabH);
	}
}

void ModMenu::RebuildDesktopControls()
{
	mControls.clear();
	if (!mExpanded)
		return;

	_Font* aBodyFont = ResolveDesktopBodyFont();
	const bool isZh = FontSupportsChinese(aBodyFont);
	const bool aInBattle = (mApp != nullptr && mApp->mBoard != nullptr && mApp->mGameScene == GameScenes::SCENE_PLAYING);

	const int aLeft = mPanelRect.mX + 32;
	const int aWidth = mPanelRect.mWidth - 64;
	const int aTop = mPanelRect.mY + 138;

	auto aAddToggle = [&](int theId, const Rect& theRect, const char* theZh, const char* theEn, bool theChecked, bool theEnabled = true) {
		DesktopControl aCtrl;
		aCtrl.mId = theId;
		aCtrl.mRect = theRect;
		aCtrl.mIsToggle = true;
		aCtrl.mIsSelected = theChecked;
		aCtrl.mEnabled = theEnabled;
		aCtrl.mAccent = theChecked ? 1 : 0;
		aCtrl.mLabel = PickLabel(isZh, theZh, theEn);
		mControls.push_back(std::move(aCtrl));
	};

	auto aAddButton = [&](int theId, const Rect& theRect, const char* theZh, const char* theEn, bool theSelected, bool theEnabled, int theAccent) {
		DesktopControl aCtrl;
		aCtrl.mId = theId;
		aCtrl.mRect = theRect;
		aCtrl.mIsToggle = false;
		aCtrl.mIsSelected = theSelected;
		aCtrl.mEnabled = theEnabled;
		aCtrl.mAccent = theAccent;
		aCtrl.mLabel = PickLabel(isZh, theZh, theEn);
		mControls.push_back(std::move(aCtrl));
	};

	if (mActiveTab == TAB_RESOURCE)
	{
		aAddButton(ITEM_ADD_SUN, Rect(aLeft, aTop, aWidth, 42), "+1000 阳光", "+1000 Sun", false, aInBattle, 2);
		aAddToggle(ITEM_AUTO_COLLECT, Rect(aLeft, aTop + 56, aWidth, 42), "自动收集阳光/金币", "Auto Collect Sun/Coins", ModMenuConfig::gAutoCollect);
	}
	else if (mActiveTab == TAB_PLANT)
	{
		const int aRowH = 42;
		const int aGap = 10;
		aAddToggle(ITEM_NO_COOLDOWN, Rect(aLeft, aTop, aWidth, aRowH), "植物无冷却", "No Cooldown", ModMenuConfig::gNoCooldown);
		aAddToggle(ITEM_INVINCIBLE_PLANTS, Rect(aLeft, aTop + (aRowH + aGap) * 1, aWidth, aRowH), "植物无敌", "Invincible Plants", ModMenuConfig::gInvinciblePlants);
		aAddToggle(ITEM_FREE_OVERLAP_PLANTING, Rect(aLeft, aTop + (aRowH + aGap) * 2, aWidth, aRowH), "自由叠种", "Free Overlap Planting", ModMenuConfig::gFreeOverlapPlanting);
		aAddToggle(ITEM_FAST_ATTACK, Rect(aLeft, aTop + (aRowH + aGap) * 3, aWidth, aRowH), "2.5倍攻速", "2.5x Attack Speed", ModMenuConfig::gFastAttack);
	}
	else if (mActiveTab == TAB_BATTLE)
	{
		static constexpr const char* kSpeedLabels[4] = { "1x", "2x", "3x", "5x" };
		const int aCurSpeedIdx = SpeedToDesktopIndex(gGameSpeedMultiplier);
		const int aGap = 8;
		const int aChipW = (aWidth - aGap * 3) / 4;
		for (int i = 0; i < 4; ++i)
		{
			aAddButton(
				ITEM_SPEED_BASE + i,
				Rect(aLeft + i * (aChipW + aGap), aTop, aChipW, 38),
				kSpeedLabels[i],
				kSpeedLabels[i],
				i == aCurSpeedIdx,
				true,
				(i == aCurSpeedIdx) ? 1 : 0);
		}

		aAddToggle(ITEM_FREEZE_ZOMBIES, Rect(aLeft, aTop + 52, aWidth, 42), "冻结僵尸", "Freeze Zombies", ModMenuConfig::gFreezeZombies);

		const int aActY = aTop + 108;
		const int aActW = (aWidth - aGap * 2) / 3;
		aAddButton(ITEM_KILL_ALL_ZOMBIES, Rect(aLeft, aActY, aActW, 42), "秒杀全场僵尸", "Kill All", false, aInBattle, 3);
		aAddButton(ITEM_RESTORE_MOWERS, Rect(aLeft + (aActW + aGap), aActY, aActW, 42), "恢复小推车", "Restore Mowers", false, aInBattle, 0);
		aAddButton(ITEM_INSTANT_WIN, Rect(aLeft + (aActW + aGap) * 2, aActY, aActW, 42), "直接过关", "Instant Win", false, aInBattle, 1);
	}
	else if (mActiveTab == TAB_SANDBOX)
	{
		static constexpr const char* kZombieZh[8] = { "普通", "路障", "铁桶", "铁门", "橄榄球", "冰车", "巨人", "红眼巨人" };
		static constexpr const char* kZombieEn[8] = { "Normal", "Cone", "Bucket", "Door", "Football", "Zamboni", "Garg", "RedGarg" };
		const int aGap = 6;
		const int aColW = (aWidth - aGap * 3) / 4;
		const int aZombieH = 34;
		for (int i = 0; i < 8; ++i)
		{
			const int aRow = i / 4;
			const int aCol = i % 4;
			const bool aSel = (mSelectedSandboxZombie == i);
			aAddButton(
				ITEM_SANDBOX_ZOMBIE_BASE + i,
				Rect(aLeft + aCol * (aColW + aGap), aTop + aRow * (aZombieH + aGap), aColW, aZombieH),
				kZombieZh[i],
				kZombieEn[i],
				aSel,
				true,
				aSel ? 1 : 0);
		}

		// Row picker: Random + 1..6
		static constexpr const char* kRowZh[7] = { "随机", "1行", "2行", "3行", "4行", "5行", "6行" };
		static constexpr const char* kRowEn[7] = { "Rnd", "R1", "R2", "R3", "R4", "R5", "R6" };
		const int aRowPickerY = aTop + (aZombieH + aGap) * 2 + 8;
		const int aRowBtnW = (aWidth - aGap * 6) / 7;
		const int aRowBtnH = 32;
		for (int i = 0; i < 7; ++i)
		{
			const bool aSel = (mSelectedSandboxRow == i);
			aAddButton(
				ITEM_SANDBOX_ROW_BASE + i,
				Rect(aLeft + i * (aRowBtnW + aGap), aRowPickerY, aRowBtnW, aRowBtnH),
				kRowZh[i],
				kRowEn[i],
				aSel,
				true,
				aSel ? 1 : 0);
		}

		// 3 Sandbox action buttons
		const int aActY = aRowPickerY + aRowBtnH + 12;
		const int aActGap = 8;
		const int aActW = (aWidth - aActGap * 2) / 3;
		aAddButton(ITEM_SANDBOX_SPAWN_ONE, Rect(aLeft, aActY, aActW, 38), "刷 1 只", "Spawn 1", false, aInBattle, 1);
		aAddButton(ITEM_SANDBOX_SPAWN_ALL_ROWS, Rect(aLeft + (aActW + aActGap), aActY, aActW, 38), "全行各刷 1 只", "All Rows", false, aInBattle, 0);
		aAddButton(ITEM_SANDBOX_CLEAR_ZOMBIES, Rect(aLeft + (aActW + aActGap) * 2, aActY, aActW, 38), "清空僵尸", "Clear Zombies", false, aInBattle, 3);

		// Pause natural spawning toggle
		aAddToggle(
			ITEM_PAUSE_NATURAL_SPAWNING,
			Rect(aLeft, aActY + 48, aWidth, 38),
			"暂停自然出怪",
			"Pause Natural Spawning",
			ModMenuConfig::gPauseNaturalSpawning);
	}
	else if (mActiveTab == TAB_SYSTEM)
	{
		const int aGap = 8;
		const int aHalfW = (aWidth - aGap) / 2;
		const int aRowH = 38;
		aAddToggle(ITEM_SHOW_ZOMBIE_HEALTH_BARS, Rect(aLeft, aTop, aHalfW, aRowH), "僵尸血条", "Zombie HP Bars", ModMenuConfig::gShowZombieHealthBars);
		aAddToggle(ITEM_SHOW_DAMAGE_NUMBERS, Rect(aLeft + aHalfW + aGap, aTop, aHalfW, aRowH), "伤害飘字", "Damage Numbers", ModMenuConfig::gShowDamageNumbers);

		const int aRow2Y = aTop + aRowH + aGap;
		aAddToggle(ITEM_ENABLE_FREE_CAMERA, Rect(aLeft, aRow2Y, aHalfW, aRowH), "自由视角 1x~4x", "Free Camera 1x~4x", ModMenuConfig::gEnableFreeCamera);
		aAddToggle(ITEM_SHARPEN, Rect(aLeft + aHalfW + aGap, aRow2Y, aHalfW, aRowH), "画面锐化", "Sharpening", Sexy::gEnableSharpening);

		const int aRow3Y = aRow2Y + aRowH + aGap;
		aAddToggle(ITEM_UNLOCK_ALL, Rect(aLeft, aRow3Y, aWidth, aRowH), "解锁全部模式", "Unlock All Modes", ModMenuConfig::gUnlockAllModes);

		const int aRow4Y = aRow3Y + aRowH + 12;
		const bool aHasFeedback = (mUnlockFeedbackTicks > 0);
		aAddButton(
			ITEM_UNLOCK_ALL_SAVE,
			Rect(aLeft, aRow4Y, aWidth, 42),
			aHasFeedback ? "已全解锁并保存" : "一键全解锁存档",
			aHasFeedback ? "Unlocked & Saved!" : "Unlock All & Save",
			aHasFeedback,
			mApp != nullptr && mApp->mPlayerInfo != nullptr,
			aHasFeedback ? 1 : 2);
	}
}

int ModMenu::HitTestDesktopItem(int x, int y) const
{
	if (!mExpanded)
	{
		return mFloatButtonRect.Contains(x, y) ? ITEM_FLOAT_BUTTON : ITEM_NONE;
	}

	if (mCloseButtonRect.Contains(x, y))
		return ITEM_CLOSE_BUTTON;

	for (int i = 0; i < TAB_COUNT; ++i)
	{
		if (mTabRects[i].Contains(x, y))
			return ITEM_TAB_BASE + i;
	}

	for (const DesktopControl& aCtrl : mControls)
	{
		if (aCtrl.mRect.Contains(x, y))
			return aCtrl.mId;
	}

	if (mFloatButtonRect.Contains(x, y))
		return ITEM_FLOAT_BUTTON;

	return ITEM_NONE;
}

void ModMenu::ActivateDesktopItem(int theItemId)
{
	if (mApp == nullptr || theItemId == ITEM_NONE)
		return;

	if (theItemId == ITEM_FLOAT_BUTTON)
	{
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
		SetExpanded(!mExpanded);
		return;
	}

	if (theItemId == ITEM_CLOSE_BUTTON)
	{
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
		SetExpanded(false);
		return;
	}

	if (theItemId >= ITEM_TAB_BASE && theItemId < ITEM_TAB_BASE + TAB_COUNT)
	{
		mActiveTab = theItemId - ITEM_TAB_BASE;
		mApp->PlaySample(Sexy::SOUND_TAP);
		RebuildDesktopControls();
		MarkDirty();
		return;
	}

	if (theItemId >= ITEM_SPEED_BASE && theItemId < ITEM_SPEED_BASE + 4)
	{
		const int aIdx = theItemId - ITEM_SPEED_BASE;
		HandleNativeAction(IOSModMenu::ActionId::SET_SPEED_MULTIPLIER, aIdx, DesktopIndexToSpeed(aIdx));
		RebuildDesktopControls();
		MarkDirty();
		return;
	}

	if (theItemId >= ITEM_SANDBOX_ZOMBIE_BASE && theItemId < ITEM_SANDBOX_ZOMBIE_BASE + 8)
	{
		mSelectedSandboxZombie = theItemId - ITEM_SANDBOX_ZOMBIE_BASE;
		mApp->PlaySample(Sexy::SOUND_TAP);
		RebuildDesktopControls();
		MarkDirty();
		return;
	}

	if (theItemId >= ITEM_SANDBOX_ROW_BASE && theItemId < ITEM_SANDBOX_ROW_BASE + 7)
	{
		mSelectedSandboxRow = theItemId - ITEM_SANDBOX_ROW_BASE;
		mApp->PlaySample(Sexy::SOUND_TAP);
		RebuildDesktopControls();
		MarkDirty();
		return;
	}

	switch (theItemId)
	{
	case ITEM_ADD_SUN:
		HandleNativeAction(IOSModMenu::ActionId::ADD_SUN, 1000, 0.0f);
		break;
	case ITEM_AUTO_COLLECT:
		HandleNativeAction(IOSModMenu::ActionId::SET_AUTO_COLLECT, ModMenuConfig::gAutoCollect ? 0 : 1, 0.0f);
		break;
	case ITEM_NO_COOLDOWN:
		HandleNativeAction(IOSModMenu::ActionId::SET_NO_COOLDOWN, ModMenuConfig::gNoCooldown ? 0 : 1, 0.0f);
		break;
	case ITEM_INVINCIBLE_PLANTS:
		HandleNativeAction(IOSModMenu::ActionId::SET_INVINCIBLE_PLANTS, ModMenuConfig::gInvinciblePlants ? 0 : 1, 0.0f);
		break;
	case ITEM_FREE_OVERLAP_PLANTING:
		HandleNativeAction(IOSModMenu::ActionId::SET_FREE_OVERLAP_PLANTING, ModMenuConfig::gFreeOverlapPlanting ? 0 : 1, 0.0f);
		break;
	case ITEM_FAST_ATTACK:
		HandleNativeAction(IOSModMenu::ActionId::SET_FAST_ATTACK, ModMenuConfig::gFastAttack ? 0 : 1, 0.0f);
		break;
	case ITEM_FREEZE_ZOMBIES:
		HandleNativeAction(IOSModMenu::ActionId::SET_FREEZE_ZOMBIES, ModMenuConfig::gFreezeZombies ? 0 : 1, 0.0f);
		break;
	case ITEM_KILL_ALL_ZOMBIES:
		HandleNativeAction(IOSModMenu::ActionId::KILL_ALL_ZOMBIES, 1, 0.0f);
		break;
	case ITEM_RESTORE_MOWERS:
		HandleNativeAction(IOSModMenu::ActionId::RESTORE_MOWERS, 1, 0.0f);
		break;
	case ITEM_INSTANT_WIN:
		HandleNativeAction(IOSModMenu::ActionId::INSTANT_WIN, 1, 0.0f);
		break;
	case ITEM_SANDBOX_SPAWN_ONE:
	{
		const int aRow = (mSelectedSandboxRow <= 0) ? -1 : (mSelectedSandboxRow - 1);
		HandleNativeAction(IOSModMenu::ActionId::SANDBOX_SPAWN_ONE, mSelectedSandboxZombie, static_cast<float>(aRow));
		break;
	}
	case ITEM_SANDBOX_SPAWN_ALL_ROWS:
		HandleNativeAction(IOSModMenu::ActionId::SANDBOX_SPAWN_ALL_ROWS, mSelectedSandboxZombie, -1.0f);
		break;
	case ITEM_SANDBOX_CLEAR_ZOMBIES:
		HandleNativeAction(IOSModMenu::ActionId::SANDBOX_CLEAR_ZOMBIES, 1, 0.0f);
		break;
	case ITEM_PAUSE_NATURAL_SPAWNING:
		HandleNativeAction(IOSModMenu::ActionId::SET_PAUSE_NATURAL_SPAWNING, ModMenuConfig::gPauseNaturalSpawning ? 0 : 1, 0.0f);
		break;
	case ITEM_SHOW_ZOMBIE_HEALTH_BARS:
		HandleNativeAction(IOSModMenu::ActionId::SET_SHOW_ZOMBIE_HEALTH_BARS, ModMenuConfig::gShowZombieHealthBars ? 0 : 1, 0.0f);
		break;
	case ITEM_SHOW_DAMAGE_NUMBERS:
		HandleNativeAction(IOSModMenu::ActionId::SET_SHOW_DAMAGE_NUMBERS, ModMenuConfig::gShowDamageNumbers ? 0 : 1, 0.0f);
		break;
	case ITEM_ENABLE_FREE_CAMERA:
		HandleNativeAction(IOSModMenu::ActionId::SET_ENABLE_FREE_CAMERA, ModMenuConfig::gEnableFreeCamera ? 0 : 1, 0.0f);
		break;
	case ITEM_SHARPEN:
		HandleNativeAction(IOSModMenu::ActionId::SET_SHARPEN, Sexy::gEnableSharpening ? 0 : 1, 0.0f);
		break;
	case ITEM_UNLOCK_ALL:
		HandleNativeAction(IOSModMenu::ActionId::SET_UNLOCK_ALL, ModMenuConfig::gUnlockAllModes ? 0 : 1, 0.0f);
		break;
	case ITEM_UNLOCK_ALL_SAVE:
		HandleNativeAction(IOSModMenu::ActionId::UNLOCK_ALL_SAVE, 1, 0.0f);
		if (mApp->mPlayerInfo != nullptr)
		{
			mUnlockFeedbackTicks = 180;
		}
		break;
	default:
		break;
	}

	RebuildDesktopControls();
	MarkDirty();
}

void ModMenu::MouseMove(int x, int y)
{
	Widget::MouseMove(x, y);
	mHoverX = x;
	mHoverY = y;
	MarkDirty();
}

void ModMenu::MouseDrag(int x, int y)
{
	Widget::MouseDrag(x, y);
	mHoverX = x;
	mHoverY = y;
	if (mPressedItemId != ITEM_NONE)
	{
		MarkDirty();
	}
}

void ModMenu::MouseDown(int x, int y, int theClickCount)
{
	Widget::MouseDown(x, y, theClickCount);
	mHoverX = x;
	mHoverY = y;
	if (theClickCount <= 0)
		return;

	mPressedItemId = HitTestDesktopItem(x, y);
	MarkDirty();
}

void ModMenu::MouseUp(int x, int y, int theClickCount)
{
	Widget::MouseUp(x, y, theClickCount);
	mHoverX = x;
	mHoverY = y;
	const int aPressed = mPressedItemId;
	mPressedItemId = ITEM_NONE;

	if (theClickCount <= 0)
	{
		MarkDirty();
		return;
	}

	const int aReleased = HitTestDesktopItem(x, y);
	if (aPressed != ITEM_NONE && aPressed == aReleased)
	{
		ActivateDesktopItem(aReleased);
		return;
	}

	if (mExpanded && aPressed == ITEM_NONE && !mPanelRect.Contains(x, y) && !mFloatButtonRect.Contains(x, y))
	{
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
		SetExpanded(false);
		return;
	}

	MarkDirty();
}

void ModMenu::MouseWheel(int /*theDelta*/)
{
	// Absorb wheel events while ModMenu is expanded so camera zoom does not trigger underneath.
}

void ModMenu::KeyDown(KeyCode theKey)
{
	if (mExpanded && theKey == KeyCode::KEYCODE_ESCAPE)
	{
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
		SetExpanded(false);
		return;
	}
	Widget::KeyDown(theKey);
}

void ModMenu::DrawDesktopStonePanel(Graphics* g, const Rect& theRect) const
{
	if (!Sexy::IMAGE_DIALOG_TOPLEFT || !Sexy::IMAGE_DIALOG_TOPMIDDLE || !Sexy::IMAGE_DIALOG_TOPRIGHT ||
		!Sexy::IMAGE_DIALOG_CENTERLEFT || !Sexy::IMAGE_DIALOG_CENTERMIDDLE || !Sexy::IMAGE_DIALOG_CENTERRIGHT ||
		!Sexy::IMAGE_DIALOG_BOTTOMLEFT || !Sexy::IMAGE_DIALOG_BOTTOMMIDDLE || !Sexy::IMAGE_DIALOG_BOTTOMRIGHT)
	{
		g->SetColor(Color(38, 42, 48, 240));
		g->FillRect(theRect);
		g->SetColor(Color(160, 170, 180, 220));
		g->DrawRect(theRect);
		return;
	}

	const int aRepeatX = std::max(1, (theRect.mWidth - Sexy::IMAGE_DIALOG_TOPRIGHT->mWidth - Sexy::IMAGE_DIALOG_TOPLEFT->mWidth) / std::max(1, Sexy::IMAGE_DIALOG_TOPMIDDLE->mWidth));
	const int aRepeatY = std::max(1, (theRect.mHeight - Sexy::IMAGE_DIALOG_TOPLEFT->mHeight - Sexy::IMAGE_DIALOG_BOTTOMLEFT->mHeight - kDialogHeaderOffset) / std::max(1, Sexy::IMAGE_DIALOG_CENTERLEFT->mHeight));

	int aPosX = theRect.mX;
	int aPosY = theRect.mY + kDialogHeaderOffset;
	g->DrawImage(Sexy::IMAGE_DIALOG_TOPLEFT, aPosX, aPosY);
	aPosX += Sexy::IMAGE_DIALOG_TOPLEFT->mWidth;
	for (int i = 0; i < aRepeatX; ++i)
	{
		g->DrawImage(Sexy::IMAGE_DIALOG_TOPMIDDLE, aPosX, aPosY);
		aPosX += Sexy::IMAGE_DIALOG_TOPMIDDLE->mWidth;
	}
	g->DrawImage(Sexy::IMAGE_DIALOG_TOPRIGHT, aPosX, aPosY);

	aPosY += Sexy::IMAGE_DIALOG_TOPRIGHT->mHeight;
	for (int y = 0; y < aRepeatY; ++y)
	{
		aPosX = theRect.mX;
		g->DrawImage(Sexy::IMAGE_DIALOG_CENTERLEFT, aPosX, aPosY);
		aPosX += Sexy::IMAGE_DIALOG_CENTERLEFT->mWidth;
		for (int x = 0; x < aRepeatX; ++x)
		{
			g->DrawImage(Sexy::IMAGE_DIALOG_CENTERMIDDLE, aPosX, aPosY);
			aPosX += Sexy::IMAGE_DIALOG_CENTERMIDDLE->mWidth;
		}
		g->DrawImage(Sexy::IMAGE_DIALOG_CENTERRIGHT, aPosX, aPosY);
		aPosY += Sexy::IMAGE_DIALOG_CENTERLEFT->mHeight;
	}

	aPosX = theRect.mX;
	g->DrawImage(Sexy::IMAGE_DIALOG_BOTTOMLEFT, aPosX, aPosY);
	aPosX += Sexy::IMAGE_DIALOG_BOTTOMLEFT->mWidth;
	for (int i = 0; i < aRepeatX; ++i)
	{
		g->DrawImage(Sexy::IMAGE_DIALOG_BOTTOMMIDDLE, aPosX, aPosY);
		aPosX += Sexy::IMAGE_DIALOG_BOTTOMMIDDLE->mWidth;
	}
	g->DrawImage(Sexy::IMAGE_DIALOG_BOTTOMRIGHT, aPosX, aPosY);

	if (Sexy::IMAGE_DIALOG_HEADER)
	{
		g->DrawImage(Sexy::IMAGE_DIALOG_HEADER, theRect.mX + (theRect.mWidth - Sexy::IMAGE_DIALOG_HEADER->mWidth) / 2 - 5, theRect.mY);
	}
}

void ModMenu::Draw(Graphics* g)
{
	if (!mVisible)
		return;

	_Font* aBodyFont = ResolveDesktopBodyFont();
	_Font* aTitleFont = ResolveDesktopTitleFont();
	if (aBodyFont == nullptr)
		return;

	const bool isZh = FontSupportsChinese(aBodyFont);
	const bool aHasCheat = HasAnyActiveCheat();

	if (!mExpanded)
	{
		const bool aPressed = (mPressedItemId == ITEM_FLOAT_BUTTON);
		const bool aHovered = mFloatButtonRect.Contains(mHoverX, mHoverY);
		DrawStoneButton(g, mFloatButtonRect.mX, mFloatButtonRect.mY, mFloatButtonRect.mWidth, mFloatButtonRect.mHeight, aPressed, aHovered || aHasCheat, "");

		const int aOff = aPressed ? 1 : 0;
		if (aHasCheat)
		{
			g->SetColor(Color(75, 250, 100, 255));
			g->FillRect(mFloatButtonRect.mX + 8 + aOff, mFloatButtonRect.mY + (mFloatButtonRect.mHeight - 6) / 2 + aOff, 6, 6);
		}
		const Color aTextCol = aHasCheat ? Color(105, 255, 115) : Color(70, 235, 80);
		const int aTextX = mFloatButtonRect.mX + mFloatButtonRect.mWidth / 2 + (aHasCheat ? 4 : 0) + aOff;
		const int aTextY = mFloatButtonRect.mY + mFloatButtonRect.mHeight / 2 + aBodyFont->GetAscent() / 2 - 2 + aOff;
		PvzpDrawString(g, "YXmod", aTextX, aTextY, aBodyFont, aTextCol, DrawStringJustification::DS_ALIGN_CENTER);
		return;
	}

	// Dimmed full-screen backdrop
	g->SetColor(Color(0, 0, 0, 150));
	g->FillRect(0, 0, mWidth, mHeight);

	// Tombstone 9-slice panel
	DrawDesktopStonePanel(g, mPanelRect);

	// Header title
	const int aTitleY = mPanelRect.mY + 60;
	PvzpDrawString(
		g,
		"yixin Hacker Edit [F1]",
		mPanelRect.mX + mPanelRect.mWidth / 2 - 12,
		aTitleY,
		aTitleFont,
		Color(235, 200, 110),
		DrawStringJustification::DS_ALIGN_CENTER);

	// Close button ("X")
	const bool aClosePressed = (mPressedItemId == ITEM_CLOSE_BUTTON);
	const bool aCloseHover = mCloseButtonRect.Contains(mHoverX, mHoverY);
	g->SetColor(aClosePressed ? Color(125, 36, 36, 235) : (aCloseHover ? Color(165, 52, 52, 235) : Color(62, 42, 46, 225)));
	g->FillRect(mCloseButtonRect);
	g->SetColor(aCloseHover ? Color(255, 145, 145, 235) : Color(165, 110, 110, 210));
	g->DrawRect(mCloseButtonRect);
	PvzpDrawString(
		g,
		"X",
		mCloseButtonRect.mX + mCloseButtonRect.mWidth / 2 + (aClosePressed ? 1 : 0),
		mCloseButtonRect.mY + mCloseButtonRect.mHeight / 2 + aBodyFont->GetAscent() / 2 - 2 + (aClosePressed ? 1 : 0),
		aBodyFont,
		Color(255, 215, 215),
		DrawStringJustification::DS_ALIGN_CENTER);

	// 5 Tabs
	static constexpr const char* kTabZh[TAB_COUNT] = { "资源", "植物", "战斗", "沙盒", "系统" };
	static constexpr const char* kTabEn[TAB_COUNT] = { "Resource", "Plant", "Battle", "Sandbox", "System" };
	for (int i = 0; i < TAB_COUNT; ++i)
	{
		const Rect& r = mTabRects[i];
		const bool aActive = (mActiveTab == i);
		const bool aPressed = (mPressedItemId == ITEM_TAB_BASE + i);
		const bool aHovered = r.Contains(mHoverX, mHoverY);
		DrawStoneButton(g, r.mX, r.mY, r.mWidth, r.mHeight, aPressed, aActive || aHovered, "");

		const int aOff = aPressed ? 1 : 0;
		const Color aCol = aActive ? Color(120, 255, 120) : Color(210, 215, 220);
		PvzpDrawString(
			g,
			PickLabel(isZh, kTabZh[i], kTabEn[i]),
			r.mX + r.mWidth / 2 + aOff,
			r.mY + r.mHeight / 2 + aBodyFont->GetAscent() / 2 - 2 + aOff,
			aBodyFont,
			aCol,
			DrawStringJustification::DS_ALIGN_CENTER);
	}

	// Inner dark content tray
	const Rect aTray(mPanelRect.mX + 26, mPanelRect.mY + 130, mPanelRect.mWidth - 52, mPanelRect.mHeight - 158);
	g->SetColor(Color(16, 20, 24, 155));
	g->FillRect(aTray);
	g->SetColor(Color(90, 100, 112, 160));
	g->DrawRect(aTray);

	// Controls for active tab
	for (const DesktopControl& aCtrl : mControls)
	{
		const Rect& r = aCtrl.mRect;
		const bool aPressed = (mPressedItemId == aCtrl.mId) && aCtrl.mEnabled;
		const bool aHovered = r.Contains(mHoverX, mHoverY) && aCtrl.mEnabled;
		const int aOff = aPressed ? 1 : 0;

		if (aCtrl.mIsToggle)
		{
			g->SetColor(aHovered ? Color(46, 54, 62, 225) : Color(32, 38, 46, 215));
			g->FillRect(r);
			g->SetColor(aCtrl.mIsSelected ? Color(70, 210, 110, 220) : Color(95, 105, 118, 175));
			g->DrawRect(r);

			const int aTextY = r.mY + r.mHeight / 2 + aBodyFont->GetAscent() / 2 - 2 + aOff;
			PvzpDrawString(g, aCtrl.mLabel, r.mX + 12 + aOff, aTextY, aBodyFont, Color(238, 242, 246), DrawStringJustification::DS_ALIGN_LEFT);

			const int aBadgeW = 52;
			const int aBadgeH = 22;
			const Rect aBadge(r.mX + r.mWidth - aBadgeW - 10, r.mY + (r.mHeight - aBadgeH) / 2, aBadgeW, aBadgeH);
			g->SetColor(aCtrl.mIsSelected ? Color(36, 170, 82, 235) : Color(76, 82, 92, 220));
			g->FillRect(aBadge);
			g->SetColor(aCtrl.mIsSelected ? Color(120, 255, 150, 230) : Color(125, 132, 144, 190));
			g->DrawRect(aBadge);

			const char* aStateText = aCtrl.mIsSelected
				? PickLabel(isZh, "开", "ON")
				: PickLabel(isZh, "关", "OFF");
			PvzpDrawString(
				g,
				aStateText,
				aBadge.mX + aBadge.mWidth / 2,
				aBadge.mY + aBadge.mHeight / 2 + aBodyFont->GetAscent() / 2 - 2,
				aBodyFont,
				aCtrl.mIsSelected ? Color(255, 255, 255) : Color(205, 210, 218),
				DrawStringJustification::DS_ALIGN_CENTER);
		}
		else
		{
			Color aBg(44, 52, 62, 225);
			Color aBorder(110, 122, 136, 190);
			Color aText(235, 240, 246);

			if (!aCtrl.mEnabled)
			{
				aBg = Color(34, 38, 44, 165);
				aBorder = Color(72, 78, 86, 140);
				aText = Color(130, 136, 144);
			}
			else if (aCtrl.mAccent == 1)
			{
				aBg = aHovered ? Color(42, 148, 78, 235) : Color(32, 122, 64, 225);
				aBorder = Color(110, 245, 145, 235);
				aText = Color(255, 255, 255);
			}
			else if (aCtrl.mAccent == 2)
			{
				aBg = aHovered ? Color(172, 124, 30, 235) : Color(142, 100, 24, 225);
				aBorder = Color(255, 210, 90, 235);
				aText = Color(255, 248, 220);
			}
			else if (aCtrl.mAccent == 3)
			{
				aBg = aHovered ? Color(178, 52, 52, 235) : Color(145, 42, 42, 225);
				aBorder = Color(255, 125, 125, 230);
				aText = Color(255, 240, 240);
			}
			else if (aHovered)
			{
				aBg = Color(62, 74, 88, 235);
				aBorder = Color(155, 170, 188, 220);
			}

			g->SetColor(aBg);
			g->FillRect(r);
			g->SetColor(aBorder);
			g->DrawRect(r);

			const int aTextY = r.mY + r.mHeight / 2 + aBodyFont->GetAscent() / 2 - 2 + aOff;
			PvzpDrawString(
				g,
				aCtrl.mLabel,
				r.mX + r.mWidth / 2 + aOff,
				aTextY,
				aBodyFont,
				aText,
				DrawStringJustification::DS_ALIGN_CENTER);
		}
	}

	if (mActiveTab == TAB_SYSTEM)
	{
		const char* aHint = PickLabel(
			isZh,
			"滚轮缩放 · 中键/空手右键拖图 · R / 双击中键复位",
			"Wheel: Zoom | Mid/R-Drag: Pan | R / 2xMid: Reset");
		PvzpDrawString(
			g,
			aHint,
			mPanelRect.mX + mPanelRect.mWidth / 2,
			mPanelRect.mY + mPanelRect.mHeight - 40,
			aBodyFont,
			Color(195, 205, 215),
			DrawStringJustification::DS_ALIGN_CENTER);
	}
}

#endif // PVZP_TARGET_IOS
