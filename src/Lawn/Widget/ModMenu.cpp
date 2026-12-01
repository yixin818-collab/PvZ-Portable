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
#include "platform/ios/IOSHaptics.h"
#include "widget/Checkbox.h"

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

ModMenu::ModMenu(LawnApp* theApp)
{
	mApp = theApp;
	// Disable legacy in-engine C++ widget rendering & hit-testing completely
	mVisible = false;
	mMouseVisible = false;
	mClip = false;
	mHasAlpha = true;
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
}

ModMenu::~ModMenu()
{
	if (mNativeInitialized)
	{
		IOSModMenu::Shutdown();
		mNativeInitialized = false;
	}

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
	IOSModMenu::SetExpanded(theExpanded);
}

void ModMenu::SyncLayoutAndZOrder()
{
	if (mApp == nullptr)
		return;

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

void ModMenu::Draw(Sexy::Graphics* /*g*/)
{
	// Intentionally empty: rendered via native iOS UIKit Liquid Glass overlay (IOSModMenu).
}
