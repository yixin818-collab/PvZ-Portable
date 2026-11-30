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
#include <sstream>

#include "GameButton.h"
#include "GameSelector.h"
#include "ChallengeScreen.h"
#include "NewOptionsDialog.h"
#include "../Board.h"
#include "../Zombie.h"
#include "../LawnMower.h"
#include "../SeedPacket.h"
#include "../../LawnApp.h"
#include "../../Resources.h"
#include "../../ConstEnums.h"
#include "../../GameConstants.h"
#include "FileSystem.h"
#include "SexyAppBase.h"
#include "graphics/Graphics.h"
#include "graphics/Font.h"
#include "graphics/DisplayLayout.h"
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
		aFile << "unlock_all=" << (gUnlockAllModes ? 1 : 0) << "\n";
	}
}

namespace
{
	constexpr int kFloatBtnW = 66;
	constexpr int kFloatBtnH = 38;
	constexpr int kFloatMarginX = 10;
	constexpr int kFloatMarginBottom = 10;
	constexpr int kDialogHeaderOffset = 20;

	std::string FormatSpeedLabel(float theSpeed)
	{
		int aRounded = static_cast<int>(std::lround(theSpeed));
		return "Speed: " + std::to_string(std::max(1, aRounded)) + "x";
	}

	float NextSpeedMultiplier(float theCurrent)
	{
		if (theCurrent < 1.5f) return 2.0f;
		if (theCurrent < 2.5f) return 3.0f;
		if (theCurrent < 4.0f) return 5.0f;
		return 1.0f;
	}
}

ModMenu::ModMenu(LawnApp* theApp)
{
	mApp = theApp;
	mClip = false;
	mPriority = 100;
	mHasAlpha = true;
	mDoFinger = true;
	RebuildLayout();
}

ModMenu::~ModMenu()
{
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
		ModMenuConfig::gUnlockAllModes ||
		(gGameSpeedMultiplier > 1.05f);
}

void ModMenu::SetExpanded(bool theExpanded)
{
	if (mExpanded == theExpanded)
		return;

	mExpanded = theExpanded;
	mPressedItemId = ITEM_NONE;

	if (mExpanded)
	{
		if (mApp && mApp->mBoard && !mApp->mBoard->mPaused)
		{
			mApp->mBoard->Pause(true);
			mPausedBoardByModMenu = true;
		}
		RebuildLayout();
	}
	else
	{
		if (mPausedBoardByModMenu && mApp && mApp->mBoard && !mApp->NeedPauseGame())
		{
			mApp->mBoard->Pause(false);
		}
		mPausedBoardByModMenu = false;
		RebuildLayout();
	}

	if (mApp && mApp->mWidgetManager)
	{
		mApp->mWidgetManager->BringToFront(this);
		mApp->mWidgetManager->MarkAllDirty();
	}
}

void ModMenu::SyncLayoutAndZOrder()
{
	if (mApp == nullptr || mApp->mWidgetManager == nullptr)
		return;

	// If board was closed externally while ModMenu was open, clear pause tracking.
	if (mApp->mBoard == nullptr)
	{
		mPausedBoardByModMenu = false;
	}

	// Hide floating button during title loading screen or when a native modal dialog is open (unless already expanded).
	const bool aResourcesReady = mApp->mLoadingThreadCompleted &&
		Sexy::IMAGE_DIALOG_TOPLEFT != nullptr &&
		Sexy::IMAGE_BUTTON_LEFT != nullptr &&
		Sexy::FONT_DWARVENTODCRAFT18 != nullptr &&
		Sexy::FONT_BRIANNETOD16 != nullptr;

	const bool aHideForDialog = (!mExpanded && mApp->GetDialogCount() > 0);
	const bool aShouldShow = aResourcesReady && !aHideForDialog;
	if (mVisible != aShouldShow)
	{
		SetVisible(aShouldShow);
	}

	if (!aShouldShow)
		return;

	RebuildLayout();

	// Keep ModMenu at the top of the non-modal widget stack so touches hit it before Board/GameSelector.
	if (mParent == mApp->mWidgetManager.get())
	{
		mApp->mWidgetManager->BringToFront(this);
	}
}

void ModMenu::RebuildLayout()
{
	const DisplayMetrics& aMetrics = Sexy::GetDisplayMetrics();
	Rect aSafe = Sexy::GetSafeAreaLogicalRect();
	if (aSafe.mWidth <= 0 || aSafe.mHeight <= 0)
	{
		aSafe = Rect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
	}

	int aViewLeft = static_cast<int>(std::floor(aMetrics.mViewLeft));
	int aViewWidth = std::max(BOARD_WIDTH, static_cast<int>(std::ceil(aMetrics.mViewWidth)));
	int aViewHeight = std::max(BOARD_HEIGHT, static_cast<int>(std::ceil(aMetrics.mViewHeight)));

	// Floating "YX" button anchored inside bottom-left safe area (clear of Dynamic Island, SeedBank, and progress bar)
	int aFloatX = aSafe.mX + kFloatMarginX;
	int aFloatY = aSafe.mY + aSafe.mHeight - kFloatBtnH - kFloatMarginBottom;

	if (!mExpanded)
	{
		if (mX != aFloatX || mY != aFloatY || mWidth != kFloatBtnW || mHeight != kFloatBtnH)
		{
			Resize(aFloatX, aFloatY, kFloatBtnW, kFloatBtnH);
		}
		mFloatButtonRect = Rect(0, 0, kFloatBtnW, kFloatBtnH);
		return;
	}

	// Expanded: cover the full active logical viewport to intercept 100% of touches (zero click-through)
	if (mX != aViewLeft || mY != 0 || mWidth != aViewWidth || mHeight != aViewHeight)
	{
		Resize(aViewLeft, 0, aViewWidth, aViewHeight);
	}

	// Local coordinates inside ModMenu widget (origin at mX, mY)
	mFloatButtonRect = Rect(aFloatX - mX, aFloatY - mY, kFloatBtnW, kFloatBtnH);

	// Centered tombstone panel clamped cleanly inside safe area
	int aMaxPanelW = std::max(460, aSafe.mWidth - 24);
	int aMaxPanelH = std::max(380, aSafe.mHeight - 20);
	int aPanelW = std::min(568, aMaxPanelW);
	int aPanelH = std::min(436, aMaxPanelH);

	// Snap panel size to tile multiples of IMAGE_DIALOG_TOPMIDDLE / CENTERLEFT if loaded so 9-slice seams stay pixel-perfect
	if (Sexy::IMAGE_DIALOG_TOPLEFT && Sexy::IMAGE_DIALOG_TOPMIDDLE && Sexy::IMAGE_DIALOG_TOPRIGHT &&
		Sexy::IMAGE_DIALOG_CENTERLEFT && Sexy::IMAGE_DIALOG_BOTTOMLEFT)
	{
		int aEdgeW = Sexy::IMAGE_DIALOG_TOPLEFT->mWidth + Sexy::IMAGE_DIALOG_TOPRIGHT->mWidth;
		int aTileW = std::max(1, Sexy::IMAGE_DIALOG_TOPMIDDLE->mWidth);
		int aRepeatX = std::max(1, (aPanelW - aEdgeW) / aTileW);
		aPanelW = aEdgeW + aRepeatX * aTileW;

		int aEdgeH = Sexy::IMAGE_DIALOG_TOPLEFT->mHeight + Sexy::IMAGE_DIALOG_BOTTOMLEFT->mHeight + kDialogHeaderOffset;
		int aTileH = std::max(1, Sexy::IMAGE_DIALOG_CENTERLEFT->mHeight);
		int aRepeatY = std::max(1, (aPanelH - aEdgeH) / aTileH);
		aPanelH = aEdgeH + aRepeatY * aTileH;
	}

	int aPanelX = (aSafe.mX - mX) + (aSafe.mWidth - aPanelW) / 2;
	int aPanelY = (aSafe.mY - mY) + (aSafe.mHeight - aPanelH) / 2;
	mPanelRect = Rect(aPanelX, aPanelY, aPanelW, aPanelH);

	// Close button ("X") at top-right inside stone header frame
	mCloseButtonRect = Rect(mPanelRect.mX + mPanelRect.mWidth - 68, mPanelRect.mY + 34, 44, 36);

	// 4 thumb-friendly tab buttons
	const int aContentPadX = 34;
	const int aTabGap = 8;
	const int aTabsY = mPanelRect.mY + 86;
	const int aTabsTotalW = mPanelRect.mWidth - aContentPadX * 2;
	const int aTabW = (aTabsTotalW - aTabGap * (TAB_COUNT - 1)) / TAB_COUNT;
	const int aTabH = 40;
	for (int i = 0; i < TAB_COUNT; ++i)
	{
		mTabRects[i] = Rect(mPanelRect.mX + aContentPadX + i * (aTabW + aTabGap), aTabsY, aTabW, aTabH);
	}

	RebuildItems();
}

void ModMenu::RebuildItems()
{
	mItems.clear();

	auto AddToggle = [&](int theId, const std::string& theLabel, bool theState, bool theRequiresBoard = false)
	{
		MenuItem aItem;
		aItem.mId = theId;
		aItem.mLabel = theLabel;
		aItem.mIsToggle = true;
		aItem.mToggleState = theState;
		aItem.mRequiresBoard = theRequiresBoard;
		mItems.push_back(std::move(aItem));
	};

	auto AddAction = [&](int theId, const std::string& theLabel, bool theRequiresBoard = false)
	{
		MenuItem aItem;
		aItem.mId = theId;
		aItem.mLabel = theLabel;
		aItem.mIsToggle = false;
		aItem.mToggleState = false;
		aItem.mRequiresBoard = theRequiresBoard;
		mItems.push_back(std::move(aItem));
	};

	switch (mActiveTab)
	{
	case TAB_RESOURCES:
		AddAction(ITEM_ADD_SUN, "+1000 Sun", true);
		AddToggle(ITEM_AUTO_COLLECT, "Auto Collect", ModMenuConfig::gAutoCollect, false);
		break;

	case TAB_PLANTS:
		AddToggle(ITEM_NO_COOLDOWN, "No CD", ModMenuConfig::gNoCooldown, false);
		AddToggle(ITEM_INVINCIBLE_PLANTS, "God Plants", ModMenuConfig::gInvinciblePlants, false);
		AddToggle(ITEM_FREE_PLANT, "Free Plant", ModMenuConfig::gFreeOverlapPlanting, false);
		AddToggle(ITEM_FAST_ATTACK, "2.5x Atk Spd", ModMenuConfig::gFastAttack, false);
		break;

	case TAB_BATTLE:
		AddAction(ITEM_SPEED_CYCLE, FormatSpeedLabel(gGameSpeedMultiplier), false);
		AddAction(ITEM_KILL_ALL_ZOMBIES, "Kill All Zombies", true);
		AddToggle(ITEM_FREEZE_ZOMBIES, "Freeze Zombies", ModMenuConfig::gFreezeZombies, false);
		AddAction(ITEM_RESTORE_MOWERS, "Restore Mowers", true);
		AddAction(ITEM_INSTANT_WIN, "Instant Win", true);
		break;

	case TAB_MISC:
		AddToggle(ITEM_HAPTICS, "Haptics", gHapticsEnabled, false);
		AddToggle(ITEM_SHARPEN, "Sharpen", Sexy::gEnableSharpening, false);
		AddToggle(ITEM_UNLOCK_ALL, "Unlock All", ModMenuConfig::gUnlockAllModes, false);
		break;
	}

	// 2-column touch-optimized grid inside stone panel
	const int aPadX = 34;
	const int aStartY = mPanelRect.mY + 142;
	const int aColGap = 14;
	const int aRowGap = 14;
	const int aBtnW = (mPanelRect.mWidth - aPadX * 2 - aColGap) / 2;
	const int aBtnH = 54;

	for (size_t i = 0; i < mItems.size(); ++i)
	{
		int aCol = static_cast<int>(i % 2);
		int aRow = static_cast<int>(i / 2);
		mItems[i].mRect = Rect(
			mPanelRect.mX + aPadX + aCol * (aBtnW + aColGap),
			aStartY + aRow * (aBtnH + aRowGap),
			aBtnW,
			aBtnH
		);
	}
}

int ModMenu::HitTestItem(int x, int y) const
{
	if (!mExpanded)
	{
		return mFloatButtonRect.Contains(x, y) ? ITEM_FLOAT_BUTTON : ITEM_NONE;
	}

	if (mCloseButtonRect.Contains(x, y))
		return ITEM_CLOSE_BUTTON;

	if (mFloatButtonRect.Contains(x, y))
		return ITEM_FLOAT_BUTTON;

	for (int i = 0; i < TAB_COUNT; ++i)
	{
		if (mTabRects[i].Contains(x, y))
			return ITEM_TAB_BASE + i;
	}

	for (const MenuItem& aItem : mItems)
	{
		if (aItem.mRect.Contains(x, y))
			return aItem.mId;
	}

	return ITEM_NONE;
}

void ModMenu::ExecuteItem(int theItemId)
{
	if (mApp == nullptr)
		return;

	Board* aBoard = mApp->mBoard;

	if (theItemId == ITEM_FLOAT_BUTTON)
	{
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
		IOSHaptics::PlayLight();
		SetExpanded(!mExpanded);
		return;
	}

	if (theItemId == ITEM_CLOSE_BUTTON)
	{
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
		IOSHaptics::PlayLight();
		SetExpanded(false);
		return;
	}

	if (theItemId >= ITEM_TAB_BASE && theItemId < ITEM_TAB_BASE + TAB_COUNT)
	{
		mActiveTab = theItemId - ITEM_TAB_BASE;
		mApp->PlaySample(Sexy::SOUND_TAP);
		IOSHaptics::PlayLight();
		RebuildItems();
		MarkDirty();
		return;
	}

	switch (theItemId)
	{
	case ITEM_ADD_SUN:
		if (aBoard)
		{
			aBoard->AddSunMoney(1000);
			mApp->PlaySample(Sexy::SOUND_POINTS);
			IOSHaptics::PlayLight();
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case ITEM_AUTO_COLLECT:
		ModMenuConfig::gAutoCollect = !ModMenuConfig::gAutoCollect;
		ModMenuConfig::Save();
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case ITEM_NO_COOLDOWN:
		ModMenuConfig::gNoCooldown = !ModMenuConfig::gNoCooldown;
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

	case ITEM_INVINCIBLE_PLANTS:
		ModMenuConfig::gInvinciblePlants = !ModMenuConfig::gInvinciblePlants;
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case ITEM_FREE_PLANT:
		ModMenuConfig::gFreeOverlapPlanting = !ModMenuConfig::gFreeOverlapPlanting;
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case ITEM_FAST_ATTACK:
		ModMenuConfig::gFastAttack = !ModMenuConfig::gFastAttack;
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case ITEM_SPEED_CYCLE:
		gGameSpeedMultiplier = NextSpeedMultiplier(gGameSpeedMultiplier);
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case ITEM_KILL_ALL_ZOMBIES:
		if (aBoard && mApp->mGameScene == GameScenes::SCENE_PLAYING)
		{
			for (Zombie* aZombie : aBoard->mZombies)
			{
				if (aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mMindControlled)
					continue;

				// Use normal TakeDamage with lethal damage so Boss / special levels trigger proper death & award flows.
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

	case ITEM_FREEZE_ZOMBIES:
		ModMenuConfig::gFreezeZombies = !ModMenuConfig::gFreezeZombies;
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case ITEM_RESTORE_MOWERS:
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

	case ITEM_INSTANT_WIN:
		if (aBoard && mApp->mGameScene == GameScenes::SCENE_PLAYING && aBoard->mBoardFadeOutCounter < 0)
		{
			mApp->PlaySample(Sexy::SOUND_CHIME);
			IOSHaptics::PlayMedium();
			SetExpanded(false);
			aBoard->FadeOutLevel();
			return;
		}
		else
		{
			mApp->PlaySample(Sexy::SOUND_BUZZER);
		}
		break;

	case ITEM_HAPTICS:
		gHapticsEnabled = !gHapticsEnabled;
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

	case ITEM_SHARPEN:
		Sexy::gEnableSharpening = !Sexy::gEnableSharpening;
		ModMenuConfig::Save();
		mApp->PlaySample(Sexy::SOUND_BUTTONCLICK);
		IOSHaptics::PlayLight();
		break;

	case ITEM_UNLOCK_ALL:
		ModMenuConfig::gUnlockAllModes = !ModMenuConfig::gUnlockAllModes;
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

	default:
		break;
	}

	RebuildItems();
	MarkDirty();
}

void ModMenu::MouseDown(int x, int y, int theClickCount)
{
	Widget::MouseDown(x, y, theClickCount);
	if (theClickCount <= 0)
		return;

	mPressedItemId = HitTestItem(x, y);
	MarkDirty();
}

void ModMenu::MouseDrag(int x, int y)
{
	Widget::MouseDrag(x, y);
	if (mPressedItemId != ITEM_NONE)
	{
		MarkDirty();
	}
}

void ModMenu::MouseUp(int x, int y, int theClickCount)
{
	Widget::MouseUp(x, y, theClickCount);
	int aPressed = mPressedItemId;
	mPressedItemId = ITEM_NONE;

	if (theClickCount <= 0)
	{
		MarkDirty();
		return;
	}

	int aReleased = HitTestItem(x, y);
	if (aPressed != ITEM_NONE && aPressed == aReleased)
	{
		ExecuteItem(aReleased);
		return;
	}

	// Tapping outside the stone panel when expanded closes the Mod Menu without leaking clicks to the lawn.
	if (mExpanded && aPressed == ITEM_NONE && !mPanelRect.Contains(x, y) && !mFloatButtonRect.Contains(x, y))
	{
		mApp->PlaySample(Sexy::SOUND_GRAVEBUTTON);
		IOSHaptics::PlayLight();
		SetExpanded(false);
		return;
	}

	MarkDirty();
}

void ModMenu::DrawStonePanel(Graphics* g, const Rect& theRect) const
{
	if (!Sexy::IMAGE_DIALOG_TOPLEFT || !Sexy::IMAGE_DIALOG_TOPMIDDLE || !Sexy::IMAGE_DIALOG_TOPRIGHT ||
		!Sexy::IMAGE_DIALOG_CENTERLEFT || !Sexy::IMAGE_DIALOG_CENTERMIDDLE || !Sexy::IMAGE_DIALOG_CENTERRIGHT ||
		!Sexy::IMAGE_DIALOG_BOTTOMLEFT || !Sexy::IMAGE_DIALOG_BOTTOMMIDDLE || !Sexy::IMAGE_DIALOG_BOTTOMRIGHT)
	{
		return;
	}

	int aRepeatX = std::max(1, (theRect.mWidth - Sexy::IMAGE_DIALOG_TOPRIGHT->mWidth - Sexy::IMAGE_DIALOG_TOPLEFT->mWidth) / Sexy::IMAGE_DIALOG_TOPMIDDLE->mWidth);
	int aRepeatY = std::max(1, (theRect.mHeight - Sexy::IMAGE_DIALOG_TOPLEFT->mHeight - Sexy::IMAGE_DIALOG_BOTTOMLEFT->mHeight - kDialogHeaderOffset) / Sexy::IMAGE_DIALOG_CENTERLEFT->mHeight);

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

void ModMenu::DrawToggleItem(Graphics* g, const MenuItem& theItem, bool isPressed) const
{
	const Rect& r = theItem.mRect;
	DrawStoneButton(g, r.mX, r.mY, r.mWidth, r.mHeight, isPressed, theItem.mToggleState, "");

	int aPressOff = isPressed ? 1 : 0;

	// Left-aligned English label
	if (Sexy::FONT_BRIANNETOD16)
	{
		g->SetFont(Sexy::FONT_BRIANNETOD16);
		int aTextY = r.mY + (r.mHeight + Sexy::FONT_BRIANNETOD16->GetAscent()) / 2 - 2 + aPressOff;
		g->SetColor(Color(0, 0, 0, 180));
		g->DrawString(theItem.mLabel, r.mX + 17 + aPressOff, aTextY + 1);
		g->SetColor(theItem.mToggleState ? Color(235, 255, 225) : Color(215, 220, 230));
		g->DrawString(theItem.mLabel, r.mX + 16 + aPressOff, aTextY);
	}

	// High-contrast status pill on the right: bright green (ON) / dark gray (OFF)
	const int aPillW = 46;
	const int aPillH = 24;
	int aPillX = r.mX + r.mWidth - aPillW - 14 + aPressOff;
	int aPillY = r.mY + (r.mHeight - aPillH) / 2 + aPressOff;

	Color aFill = theItem.mToggleState ? Color(36, 205, 72) : Color(62, 66, 76);
	Color aBorder = theItem.mToggleState ? Color(185, 255, 195) : Color(120, 126, 140);
	g->SetColor(aFill);
	g->FillRect(aPillX, aPillY, aPillW, aPillH);
	g->SetColor(aBorder);
	g->DrawRect(aPillX, aPillY, aPillW - 1, aPillH - 1);

	if (Sexy::FONT_BRIANNETOD12)
	{
		const std::string aBadge = theItem.mToggleState ? "ON" : "OFF";
		g->SetFont(Sexy::FONT_BRIANNETOD12);
		int aStrW = Sexy::FONT_BRIANNETOD12->StringWidth(aBadge);
		int aBadgeX = aPillX + (aPillW - aStrW) / 2;
		int aBadgeY = aPillY + (aPillH + Sexy::FONT_BRIANNETOD12->GetAscent()) / 2 - 1;
		g->SetColor(Color(0, 0, 0, 170));
		g->DrawString(aBadge, aBadgeX + 1, aBadgeY + 1);
		g->SetColor(theItem.mToggleState ? Color::White : Color(185, 190, 200));
		g->DrawString(aBadge, aBadgeX, aBadgeY);
	}
}

void ModMenu::DrawActionItem(Graphics* g, const MenuItem& theItem, bool isPressed) const
{
	const Rect& r = theItem.mRect;
	const bool aEnabled = !theItem.mRequiresBoard || (mApp && mApp->mBoard != nullptr && mApp->mGameScene == GameScenes::SCENE_PLAYING);
	DrawStoneButton(g, r.mX, r.mY, r.mWidth, r.mHeight, isPressed && aEnabled, false, "");

	int aPressOff = (isPressed && aEnabled) ? 1 : 0;

	if (Sexy::FONT_BRIANNETOD16)
	{
		g->SetFont(Sexy::FONT_BRIANNETOD16);
		int aStrW = Sexy::FONT_BRIANNETOD16->StringWidth(theItem.mLabel);
		int aTextX = r.mX + (r.mWidth - aStrW) / 2 + aPressOff;
		int aTextY = r.mY + (r.mHeight + Sexy::FONT_BRIANNETOD16->GetAscent()) / 2 - 2 + aPressOff;

		g->SetColor(Color(0, 0, 0, 180));
		g->DrawString(theItem.mLabel, aTextX + 1, aTextY + 1);

		if (!aEnabled)
			g->SetColor(Color(135, 140, 150));
		else if (theItem.mId == ITEM_SPEED_CYCLE && gGameSpeedMultiplier > 1.05f)
			g->SetColor(Color(255, 240, 110));
		else
			g->SetColor(Color(130, 255, 130));

		g->DrawString(theItem.mLabel, aTextX, aTextY);
	}
}

void ModMenu::Draw(Graphics* g)
{
	if (!mVisible || !Sexy::IMAGE_BUTTON_LEFT || !Sexy::FONT_DWARVENTODCRAFT18)
		return;

	// Draw expanded modal stone panel first
	if (mExpanded)
	{
		// Dimmed full-screen backdrop
		g->SetColor(Color(0, 0, 0, 140));
		g->FillRect(0, 0, mWidth, mHeight);

		// Authentic PvZ 9-slice tombstone panel
		DrawStonePanel(g, mPanelRect);

		// Header Title
		const std::string aTitle = "YX MOD MENU";
		g->SetFont(Sexy::FONT_DWARVENTODCRAFT18);
		int aTitleW = Sexy::FONT_DWARVENTODCRAFT18->StringWidth(aTitle);
		int aTitleX = mPanelRect.mX + (mPanelRect.mWidth - aTitleW) / 2;
		int aTitleY = mPanelRect.mY + 62;
		g->SetColor(Color(0, 0, 0, 200));
		g->DrawString(aTitle, aTitleX + 1, aTitleY + 2);
		g->SetColor(Color(245, 215, 105));
		g->DrawString(aTitle, aTitleX, aTitleY);

		// Close button ("X")
		bool aCloseDown = (mPressedItemId == ITEM_CLOSE_BUTTON);
		DrawStoneButton(g, mCloseButtonRect.mX, mCloseButtonRect.mY, mCloseButtonRect.mWidth, mCloseButtonRect.mHeight, aCloseDown, false, "");
		{
			g->SetFont(Sexy::FONT_DWARVENTODCRAFT18);
			int aXW = Sexy::FONT_DWARVENTODCRAFT18->StringWidth("X");
			int aOff = aCloseDown ? 1 : 0;
			int aXX = mCloseButtonRect.mX + (mCloseButtonRect.mWidth - aXW) / 2 + aOff;
			int aXY = mCloseButtonRect.mY + (mCloseButtonRect.mHeight + Sexy::FONT_DWARVENTODCRAFT18->GetAscent()) / 2 - 2 + aOff;
			g->SetColor(Color(0, 0, 0, 190));
			g->DrawString("X", aXX + 1, aXY + 1);
			g->SetColor(Color(255, 130, 120));
			g->DrawString("X", aXX, aXY);
		}

		// Tab bar
		static const char* kTabLabels[TAB_COUNT] = { "Resources", "Plants", "Battle", "Misc" };
		for (int i = 0; i < TAB_COUNT; ++i)
		{
			const Rect& tr = mTabRects[i];
			bool aIsActive = (mActiveTab == i);
			bool aIsPressed = (mPressedItemId == ITEM_TAB_BASE + i);
			DrawStoneButton(g, tr.mX, tr.mY, tr.mWidth, tr.mHeight, aIsActive || aIsPressed, aIsActive, "");

			if (Sexy::FONT_BRIANNETOD16)
			{
				g->SetFont(Sexy::FONT_BRIANNETOD16);
				std::string aTabText = kTabLabels[i];
				int aW = Sexy::FONT_BRIANNETOD16->StringWidth(aTabText);
				int aOff = (aIsActive || aIsPressed) ? 1 : 0;
				int aTX = tr.mX + (tr.mWidth - aW) / 2 + aOff;
				int aTY = tr.mY + (tr.mHeight + Sexy::FONT_BRIANNETOD16->GetAscent()) / 2 - 2 + aOff;
				g->SetColor(Color(0, 0, 0, 190));
				g->DrawString(aTabText, aTX + 1, aTY + 1);
				g->SetColor(aIsActive ? Color(255, 240, 115) : Color(195, 205, 215));
				g->DrawString(aTabText, aTX, aTY);
			}
		}

		// Recessed dark stone well behind items
		int aWellX = mPanelRect.mX + 26;
		int aWellY = mPanelRect.mY + 132;
		int aWellW = mPanelRect.mWidth - 52;
		int aWellH = mPanelRect.mHeight - 178;
		g->SetColor(Color(22, 24, 32, 135));
		g->FillRect(aWellX, aWellY, aWellW, aWellH);
		g->SetColor(Color(90, 95, 115, 160));
		g->DrawRect(aWellX, aWellY, aWellW - 1, aWellH - 1);

		// Active tab items
		for (const MenuItem& aItem : mItems)
		{
			bool aPressed = (mPressedItemId == aItem.mId);
			if (aItem.mIsToggle)
				DrawToggleItem(g, aItem, aPressed);
			else
				DrawActionItem(g, aItem, aPressed);
		}
	}

	// Floating "YX" PvZ stone button (always visible in safe area corner)
	bool aFloatDown = (mPressedItemId == ITEM_FLOAT_BUTTON) || mExpanded;
	DrawStoneButton(g, mFloatButtonRect.mX, mFloatButtonRect.mY, mFloatButtonRect.mWidth, mFloatButtonRect.mHeight, aFloatDown, mExpanded, "");
	{
		g->SetFont(Sexy::FONT_DWARVENTODCRAFT18);
		const std::string aLabel = "YX";
		int aW = Sexy::FONT_DWARVENTODCRAFT18->StringWidth(aLabel);
		int aOff = aFloatDown ? 1 : 0;
		int aLX = mFloatButtonRect.mX + (mFloatButtonRect.mWidth - aW) / 2 + aOff;
		int aLY = mFloatButtonRect.mY + (mFloatButtonRect.mHeight + Sexy::FONT_DWARVENTODCRAFT18->GetAscent()) / 2 - 2 + aOff;

		g->SetColor(Color(0, 0, 0, 210));
		g->DrawString(aLabel, aLX + 1, aLY + 1);
		if (mExpanded)
			g->SetColor(Color(255, 240, 110));
		else if (HasAnyActiveCheat())
			g->SetColor(Color(115, 255, 115));
		else
			g->SetColor(Color(235, 225, 180));
		g->DrawString(aLabel, aLX, aLY);
	}
}
