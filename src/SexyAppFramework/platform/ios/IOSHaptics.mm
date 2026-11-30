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

#include "IOSHaptics.h"

#if PVZP_TARGET_IOS

#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>

namespace IOSHaptics
{

namespace
{
	UIImpactFeedbackGenerator* sLightGenerator = nil;
	UIImpactFeedbackGenerator* sMediumGenerator = nil;
	UIImpactFeedbackGenerator* sHeavyGenerator = nil;
	UISelectionFeedbackGenerator* sSelectionGenerator = nil;
	CFTimeInterval sLastSelectionTime = 0.0;
	constexpr CFTimeInterval kSelectionCooldownSec = 0.030; // 30ms debounce for swipe-collecting sun/coins

	void RunOnMainThread(dispatch_block_t block)
	{
		if ([NSThread isMainThread])
		{
			block();
		}
		else
		{
			dispatch_async(dispatch_get_main_queue(), block);
		}
	}

	void EnsureGeneratorsOnMainThread()
	{
		if (sLightGenerator == nil)
		{
			sLightGenerator = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
			[sLightGenerator prepare];
		}
		if (sMediumGenerator == nil)
		{
			sMediumGenerator = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleMedium];
			[sMediumGenerator prepare];
		}
		if (sHeavyGenerator == nil)
		{
			sHeavyGenerator = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleHeavy];
			[sHeavyGenerator prepare];
		}
		if (sSelectionGenerator == nil)
		{
			sSelectionGenerator = [[UISelectionFeedbackGenerator alloc] init];
			[sSelectionGenerator prepare];
		}
	}
} // namespace

void Init()
{
	RunOnMainThread(^{
		EnsureGeneratorsOnMainThread();
	});
}

void PlayLight()
{
	if (!gHapticsEnabled)
		return;

	RunOnMainThread(^{
		EnsureGeneratorsOnMainThread();
		[sLightGenerator impactOccurred];
		[sLightGenerator prepare];
	});
}

void PlaySelection()
{
	if (!gHapticsEnabled)
		return;

	const CFTimeInterval now = CACurrentMediaTime();
	if ((now - sLastSelectionTime) < kSelectionCooldownSec)
		return;
	sLastSelectionTime = now;

	RunOnMainThread(^{
		EnsureGeneratorsOnMainThread();
		[sSelectionGenerator selectionChanged];
		[sSelectionGenerator prepare];
	});
}

void PlayMedium()
{
	if (!gHapticsEnabled)
		return;

	RunOnMainThread(^{
		EnsureGeneratorsOnMainThread();
		[sMediumGenerator impactOccurred];
		[sMediumGenerator prepare];
	});
}

void PlayHeavy()
{
	if (!gHapticsEnabled)
		return;

	RunOnMainThread(^{
		EnsureGeneratorsOnMainThread();
		[sHeavyGenerator impactOccurred];
		[sHeavyGenerator prepare];
	});
}

} // namespace IOSHaptics

#endif // PVZP_TARGET_IOS
