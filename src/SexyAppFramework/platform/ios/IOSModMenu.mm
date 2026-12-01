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

#include "platform/ios/IOSModMenu.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(__APPLE__) && TARGET_OS_IOS

#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>
#include <algorithm>
#include <cmath>

namespace
{

UIWindow* ResolveHostWindow(SDL_Window* theSDLWindow)
{
	if (theSDLWindow != nullptr)
	{
		SDL_PropertiesID aProps = SDL_GetWindowProperties(theSDLWindow);
		if (aProps != 0)
		{
			void* aPtr = SDL_GetPointerProperty(aProps, SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr);
			if (aPtr != nullptr)
			{
				return (__bridge UIWindow*)aPtr;
			}
		}
	}

	NSSet<UIScene*>* aScenes = [UIApplication sharedApplication].connectedScenes;
	for (UIScene* aScene in aScenes)
	{
		if (aScene.activationState == UISceneActivationStateForegroundActive && [aScene isKindOfClass:[UIWindowScene class]])
		{
			UIWindowScene* aWindowScene = (UIWindowScene*)aScene;
			for (UIWindow* aWin in aWindowScene.windows)
			{
				if (aWin.isKeyWindow)
					return aWin;
			}
			if (aWindowScene.windows.count > 0)
				return aWindowScene.windows.firstObject;
		}
	}
	return nil;
}

int SpeedToSegmentIndex(float theSpeed)
{
	if (theSpeed < 1.5f) return 0;
	if (theSpeed < 2.5f) return 1;
	if (theSpeed < 4.0f) return 2;
	return 3;
}

float SegmentIndexToSpeed(NSInteger theIndex)
{
	switch (theIndex)
	{
		case 1: return 2.0f;
		case 2: return 3.0f;
		case 3: return 5.0f;
		default: return 1.0f;
	}
}

} // namespace

// ============================================================================
// Liquid Glass Container View with strict touch pass-through when collapsed
// ============================================================================
@interface YXModOverlayView : UIView

@property (nonatomic, assign) BOOL expanded;
@property (nonatomic, strong) UIView* pillShadowView;
@property (nonatomic, strong) UIVisualEffectView* pillBlurView;
@property (nonatomic, strong) CAGradientLayer* pillSheenLayer;
@property (nonatomic, strong) UIView* pillStatusDot;
@property (nonatomic, strong) UIButton* pillButton;

@property (nonatomic, strong) UIView* backdropView;
@property (nonatomic, strong) UIView* cardShadowView;
@property (nonatomic, strong) UIVisualEffectView* cardBlurView;
@property (nonatomic, strong) CAGradientLayer* cardSheenLayer;
@property (nonatomic, strong) UIScrollView* scrollView;
@property (nonatomic, strong) UIStackView* contentStack;

@property (nonatomic, strong) UISwitch* autoCollectSwitch;
@property (nonatomic, strong) UISwitch* noCooldownSwitch;
@property (nonatomic, strong) UISwitch* invincibleSwitch;
@property (nonatomic, strong) UISwitch* freePlantSwitch;
@property (nonatomic, strong) UISwitch* fastAttackSwitch;
@property (nonatomic, strong) UISwitch* freezeZombiesSwitch;
@property (nonatomic, strong) UISwitch* hapticsSwitch;
@property (nonatomic, strong) UISwitch* sharpenSwitch;
@property (nonatomic, strong) UISwitch* unlockAllSwitch;
@property (nonatomic, strong) UISegmentedControl* speedSegment;

@property (nonatomic, strong) UIButton* addSunButton;
@property (nonatomic, strong) UIButton* killAllButton;
@property (nonatomic, strong) UIButton* restoreMowersButton;
@property (nonatomic, strong) UIButton* instantWinButton;

@property (nonatomic, assign) BOOL hasCachedPillLayout;
@property (nonatomic, assign) CGRect cachedPillFrame;
@property (nonatomic, assign) BOOL lastActiveCheat;
@property (nonatomic, assign) BOOL lastBattleEnabled;

- (void)applyState:(const IOSModMenu::State&)state;
- (void)setExpandedState:(BOOL)expanded animated:(BOOL)animated notify:(BOOL)notify;

@end

namespace
{
	YXModOverlayView* gOverlayView = nil;
	SDL_Window* gSDLWindow = nullptr;
	IOSModMenu::ActionCallback gActionCallback;
	IOSModMenu::ExpandedCallback gExpandedCallback;
}

@implementation YXModOverlayView

- (instancetype)initWithFrame:(CGRect)frame
{
	self = [super initWithFrame:frame];
	if (self)
	{
		self.backgroundColor = [UIColor clearColor];
		self.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
		self.userInteractionEnabled = YES;
		self.hidden = YES;
		self.expanded = NO;

		[self buildBackdropAndCard];
		[self buildFloatingPill];
	}
	return self;
}

#pragma mark - Strict Touch Pass-Through

- (UIView*)hitTest:(CGPoint)point withEvent:(UIEvent*)event
{
	if (self.hidden || self.alpha < 0.01 || !self.userInteractionEnabled)
	{
		return nil;
	}

	if (self.expanded)
	{
		return [super hitTest:point withEvent:event];
	}

	// Collapsed: ONLY allow touches inside the YXmod pill; everything else passes 100% through to SDL.
	if (!self.pillShadowView.hidden && self.pillShadowView.alpha >= 0.01)
	{
		CGPoint aLocal = [self convertPoint:point toView:self.pillShadowView];
		if ([self.pillShadowView pointInside:aLocal withEvent:event])
		{
			return [self.pillShadowView hitTest:aLocal withEvent:event];
		}
	}

	return nil;
}

- (BOOL)pointInside:(CGPoint)point withEvent:(UIEvent*)event
{
	if (self.hidden || self.alpha < 0.01 || !self.userInteractionEnabled)
	{
		return NO;
	}

	if (self.expanded)
	{
		return [super pointInside:point withEvent:event];
	}

	if (!self.pillShadowView.hidden && self.pillShadowView.alpha >= 0.01)
	{
		CGPoint aLocal = [self convertPoint:point toView:self.pillShadowView];
		return [self.pillShadowView pointInside:aLocal withEvent:event];
	}

	return NO;
}

#pragma mark - Liquid Glass UI Construction

- (void)buildFloatingPill
{
	self.pillShadowView = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 78, 30)];
	self.pillShadowView.backgroundColor = [UIColor clearColor];
	self.pillShadowView.layer.shadowColor = [UIColor blackColor].CGColor;
	self.pillShadowView.layer.shadowOpacity = 0.28f;
	self.pillShadowView.layer.shadowRadius = 8.0f;
	self.pillShadowView.layer.shadowOffset = CGSizeMake(0, 3);
	[self addSubview:self.pillShadowView];

	UIBlurEffect* aBlur = [UIBlurEffect effectWithStyle:UIBlurEffectStyleSystemUltraThinMaterialDark];
	self.pillBlurView = [[UIVisualEffectView alloc] initWithEffect:aBlur];
	self.pillBlurView.frame = self.pillShadowView.bounds;
	self.pillBlurView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	self.pillBlurView.clipsToBounds = YES;
	self.pillBlurView.layer.cornerRadius = 15.0f;
	self.pillBlurView.layer.cornerCurve = kCACornerCurveContinuous;
	self.pillBlurView.layer.borderWidth = 0.75f;
	self.pillBlurView.layer.borderColor = [UIColor colorWithWhite:1.0 alpha:0.34].CGColor;
	[self.pillShadowView addSubview:self.pillBlurView];

	// Liquid Glass specular highlight gradient
	self.pillSheenLayer = [CAGradientLayer layer];
	self.pillSheenLayer.colors = @[
		(id)[UIColor colorWithWhite:1.0 alpha:0.22].CGColor,
		(id)[UIColor colorWithWhite:1.0 alpha:0.05].CGColor,
		(id)[UIColor colorWithWhite:1.0 alpha:0.00].CGColor
	];
	self.pillSheenLayer.locations = @[@0.0, @0.48, @1.0];
	self.pillSheenLayer.startPoint = CGPointMake(0.5, 0.0);
	self.pillSheenLayer.endPoint = CGPointMake(0.5, 1.0);
	[self.pillBlurView.contentView.layer addSublayer:self.pillSheenLayer];

	self.pillStatusDot = [[UIView alloc] initWithFrame:CGRectMake(9, 12, 6, 6)];
	self.pillStatusDot.backgroundColor = [UIColor colorWithRed:0.28 green:0.95 blue:0.52 alpha:1.0];
	self.pillStatusDot.layer.cornerRadius = 3.0f;
	self.pillStatusDot.layer.shadowColor = [UIColor colorWithRed:0.28 green:0.95 blue:0.52 alpha:1.0].CGColor;
	self.pillStatusDot.layer.shadowRadius = 4.0f;
	self.pillStatusDot.layer.shadowOpacity = 0.9f;
	self.pillStatusDot.layer.shadowOffset = CGSizeZero;
	self.pillStatusDot.hidden = YES;
	self.pillStatusDot.userInteractionEnabled = NO;
	[self.pillBlurView.contentView addSubview:self.pillStatusDot];

	self.pillButton = [UIButton buttonWithType:UIButtonTypeSystem];
	self.pillButton.frame = self.pillBlurView.contentView.bounds;
	self.pillButton.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	[self.pillButton setTitle:@"YXmod" forState:UIControlStateNormal];
	[self.pillButton setTitleColor:[UIColor colorWithWhite:1.0 alpha:0.96] forState:UIControlStateNormal];
	self.pillButton.titleLabel.font = [UIFont systemFontOfSize:13.0 weight:UIFontWeightSemibold];
	self.pillButton.titleLabel.adjustsFontSizeToFitWidth = YES;
	self.pillButton.titleLabel.minimumScaleFactor = 0.85f;
	[self.pillButton addTarget:self action:@selector(onPillTapped) forControlEvents:UIControlEventTouchUpInside];
	[self.pillBlurView.contentView addSubview:self.pillButton];
}

- (void)buildBackdropAndCard
{
	self.backdropView = [[UIView alloc] initWithFrame:self.bounds];
	self.backdropView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	self.backdropView.backgroundColor = [UIColor colorWithWhite:0.0 alpha:0.28];
	self.backdropView.alpha = 0.0f;
	self.backdropView.hidden = YES;

	UITapGestureRecognizer* aDismissTap = [[UITapGestureRecognizer alloc] initWithTarget:self action:@selector(onBackdropTapped)];
	aDismissTap.cancelsTouchesInView = NO;
	[self.backdropView addGestureRecognizer:aDismissTap];
	[self addSubview:self.backdropView];

	self.cardShadowView = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 420, 320)];
	self.cardShadowView.backgroundColor = [UIColor clearColor];
	self.cardShadowView.layer.shadowColor = [UIColor blackColor].CGColor;
	self.cardShadowView.layer.shadowOpacity = 0.36f;
	self.cardShadowView.layer.shadowRadius = 24.0f;
	self.cardShadowView.layer.shadowOffset = CGSizeMake(0, 12);
	self.cardShadowView.alpha = 0.0f;
	self.cardShadowView.hidden = YES;
	[self addSubview:self.cardShadowView];

	UIBlurEffect* aCardBlur = [UIBlurEffect effectWithStyle:UIBlurEffectStyleSystemThinMaterialDark];
	self.cardBlurView = [[UIVisualEffectView alloc] initWithEffect:aCardBlur];
	self.cardBlurView.frame = self.cardShadowView.bounds;
	self.cardBlurView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	self.cardBlurView.clipsToBounds = YES;
	self.cardBlurView.layer.cornerRadius = 26.0f;
	self.cardBlurView.layer.cornerCurve = kCACornerCurveContinuous;
	self.cardBlurView.layer.borderWidth = 1.0f;
	self.cardBlurView.layer.borderColor = [UIColor colorWithWhite:1.0 alpha:0.28].CGColor;
	[self.cardShadowView addSubview:self.cardBlurView];

	self.cardSheenLayer = [CAGradientLayer layer];
	self.cardSheenLayer.colors = @[
		(id)[UIColor colorWithWhite:1.0 alpha:0.15].CGColor,
		(id)[UIColor colorWithWhite:1.0 alpha:0.04].CGColor,
		(id)[UIColor colorWithWhite:1.0 alpha:0.00].CGColor
	];
	self.cardSheenLayer.locations = @[@0.0, @0.35, @1.0];
	self.cardSheenLayer.startPoint = CGPointMake(0.5, 0.0);
	self.cardSheenLayer.endPoint = CGPointMake(0.5, 1.0);
	[self.cardBlurView.contentView.layer addSublayer:self.cardSheenLayer];

	UIView* aRoot = self.cardBlurView.contentView;

	// Header
	UIView* aHeader = [[UIView alloc] init];
	aHeader.translatesAutoresizingMaskIntoConstraints = NO;
	[aRoot addSubview:aHeader];

	UILabel* aTitleLabel = [[UILabel alloc] init];
	aTitleLabel.translatesAutoresizingMaskIntoConstraints = NO;
	aTitleLabel.text = @"yixin Hacker Edit";
	aTitleLabel.textColor = [UIColor colorWithWhite:1.0 alpha:0.97];
	aTitleLabel.font = [UIFont systemFontOfSize:17.0 weight:UIFontWeightBold];
	[aHeader addSubview:aTitleLabel];

	UIButton* aCloseBtn = [UIButton buttonWithType:UIButtonTypeSystem];
	aCloseBtn.translatesAutoresizingMaskIntoConstraints = NO;
	[aCloseBtn setTitle:@"✕" forState:UIControlStateNormal];
	[aCloseBtn setTitleColor:[UIColor colorWithWhite:1.0 alpha:0.92] forState:UIControlStateNormal];
	aCloseBtn.titleLabel.font = [UIFont systemFontOfSize:14.0 weight:UIFontWeightSemibold];
	aCloseBtn.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.14];
	aCloseBtn.layer.cornerRadius = 15.0f;
	aCloseBtn.layer.borderWidth = 0.6f;
	aCloseBtn.layer.borderColor = [UIColor colorWithWhite:1.0 alpha:0.24].CGColor;
	[aCloseBtn addTarget:self action:@selector(onCloseTapped) forControlEvents:UIControlEventTouchUpInside];
	[aHeader addSubview:aCloseBtn];

	UIView* aDivider = [[UIView alloc] init];
	aDivider.translatesAutoresizingMaskIntoConstraints = NO;
	aDivider.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.14];
	[aRoot addSubview:aDivider];

	// Scrollable vertical content
	self.scrollView = [[UIScrollView alloc] init];
	self.scrollView.translatesAutoresizingMaskIntoConstraints = NO;
	self.scrollView.showsVerticalScrollIndicator = YES;
	self.scrollView.indicatorStyle = UIScrollViewIndicatorStyleWhite;
	self.scrollView.alwaysBounceVertical = YES;
	[aRoot addSubview:self.scrollView];

	self.contentStack = [[UIStackView alloc] init];
	self.contentStack.translatesAutoresizingMaskIntoConstraints = NO;
	self.contentStack.axis = UILayoutConstraintAxisVertical;
	self.contentStack.spacing = 12.0f;
	self.contentStack.alignment = UIStackViewAlignmentFill;
	[self.scrollView addSubview:self.contentStack];

	[NSLayoutConstraint activateConstraints:@[
		[aHeader.topAnchor constraintEqualToAnchor:aRoot.topAnchor],
		[aHeader.leadingAnchor constraintEqualToAnchor:aRoot.leadingAnchor],
		[aHeader.trailingAnchor constraintEqualToAnchor:aRoot.trailingAnchor],
		[aHeader.heightAnchor constraintEqualToConstant:50.0f],

		[aTitleLabel.leadingAnchor constraintEqualToAnchor:aHeader.leadingAnchor constant:20.0f],
		[aTitleLabel.centerYAnchor constraintEqualToAnchor:aHeader.centerYAnchor],

		[aCloseBtn.trailingAnchor constraintEqualToAnchor:aHeader.trailingAnchor constant:-14.0f],
		[aCloseBtn.centerYAnchor constraintEqualToAnchor:aHeader.centerYAnchor],
		[aCloseBtn.widthAnchor constraintEqualToConstant:30.0f],
		[aCloseBtn.heightAnchor constraintEqualToConstant:30.0f],

		[aDivider.topAnchor constraintEqualToAnchor:aHeader.bottomAnchor],
		[aDivider.leadingAnchor constraintEqualToAnchor:aRoot.leadingAnchor constant:16.0f],
		[aDivider.trailingAnchor constraintEqualToAnchor:aRoot.trailingAnchor constant:-16.0f],
		[aDivider.heightAnchor constraintEqualToConstant:0.5f],

		[self.scrollView.topAnchor constraintEqualToAnchor:aDivider.bottomAnchor],
		[self.scrollView.leadingAnchor constraintEqualToAnchor:aRoot.leadingAnchor],
		[self.scrollView.trailingAnchor constraintEqualToAnchor:aRoot.trailingAnchor],
		[self.scrollView.bottomAnchor constraintEqualToAnchor:aRoot.bottomAnchor],

		[self.contentStack.topAnchor constraintEqualToAnchor:self.scrollView.contentLayoutGuide.topAnchor constant:12.0f],
		[self.contentStack.leadingAnchor constraintEqualToAnchor:self.scrollView.contentLayoutGuide.leadingAnchor constant:14.0f],
		[self.contentStack.trailingAnchor constraintEqualToAnchor:self.scrollView.contentLayoutGuide.trailingAnchor constant:-14.0f],
		[self.contentStack.bottomAnchor constraintEqualToAnchor:self.scrollView.contentLayoutGuide.bottomAnchor constant:-16.0f],
		[self.contentStack.widthAnchor constraintEqualToAnchor:self.scrollView.frameLayoutGuide.widthAnchor constant:-28.0f],
	]];

	[self populateSections];
}

- (UIView*)makeSectionCardWithTitle:(NSString*)title rows:(NSArray<UIView*>*)rows
{
	UIStackView* aWrapper = [[UIStackView alloc] init];
	aWrapper.axis = UILayoutConstraintAxisVertical;
	aWrapper.spacing = 6.0f;

	UILabel* aSectionLabel = [[UILabel alloc] init];
	aSectionLabel.text = [NSString stringWithFormat:@"  %@", title];
	aSectionLabel.font = [UIFont systemFontOfSize:12.0 weight:UIFontWeightSemibold];
	aSectionLabel.textColor = [UIColor colorWithWhite:1.0 alpha:0.65];
	[aWrapper addArrangedSubview:aSectionLabel];

	UIView* aBox = [[UIView alloc] init];
	aBox.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.08];
	aBox.layer.cornerRadius = 16.0f;
	aBox.layer.cornerCurve = kCACornerCurveContinuous;
	aBox.layer.borderWidth = 0.6f;
	aBox.layer.borderColor = [UIColor colorWithWhite:1.0 alpha:0.16].CGColor;
	[aWrapper addArrangedSubview:aBox];

	UIStackView* aRowStack = [[UIStackView alloc] init];
	aRowStack.translatesAutoresizingMaskIntoConstraints = NO;
	aRowStack.axis = UILayoutConstraintAxisVertical;
	aRowStack.spacing = 0.0f;
	[aBox addSubview:aRowStack];

	[NSLayoutConstraint activateConstraints:@[
		[aRowStack.topAnchor constraintEqualToAnchor:aBox.topAnchor],
		[aRowStack.leadingAnchor constraintEqualToAnchor:aBox.leadingAnchor],
		[aRowStack.trailingAnchor constraintEqualToAnchor:aBox.trailingAnchor],
		[aRowStack.bottomAnchor constraintEqualToAnchor:aBox.bottomAnchor],
	]];

	for (NSUInteger i = 0; i < rows.count; ++i)
	{
		[aRowStack addArrangedSubview:rows[i]];
		if (i + 1 < rows.count)
		{
			UIView* aSepContainer = [[UIView alloc] init];
			aSepContainer.translatesAutoresizingMaskIntoConstraints = NO;
			[aSepContainer.heightAnchor constraintEqualToConstant:0.5f].active = YES;

			UIView* aSep = [[UIView alloc] init];
			aSep.translatesAutoresizingMaskIntoConstraints = NO;
			aSep.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.12];
			[aSepContainer addSubview:aSep];
			[NSLayoutConstraint activateConstraints:@[
				[aSep.leadingAnchor constraintEqualToAnchor:aSepContainer.leadingAnchor constant:14.0f],
				[aSep.trailingAnchor constraintEqualToAnchor:aSepContainer.trailingAnchor constant:-14.0f],
				[aSep.topAnchor constraintEqualToAnchor:aSepContainer.topAnchor],
				[aSep.bottomAnchor constraintEqualToAnchor:aSepContainer.bottomAnchor],
			]];
			[aRowStack addArrangedSubview:aSepContainer];
		}
	}

	return aWrapper;
}

- (UIView*)makeSwitchRowWithTitle:(NSString*)title action:(SEL)selector outSwitch:(UISwitch* __strong *)outSwitch
{
	UIView* aRow = [[UIView alloc] init];
	aRow.translatesAutoresizingMaskIntoConstraints = NO;
	[aRow.heightAnchor constraintEqualToConstant:44.0f].active = YES;

	UILabel* aLabel = [[UILabel alloc] init];
	aLabel.translatesAutoresizingMaskIntoConstraints = NO;
	aLabel.text = title;
	aLabel.textColor = [UIColor colorWithWhite:1.0 alpha:0.94];
	aLabel.font = [UIFont systemFontOfSize:14.5 weight:UIFontWeightMedium];
	[aRow addSubview:aLabel];

	UISwitch* aSw = [[UISwitch alloc] init];
	aSw.translatesAutoresizingMaskIntoConstraints = NO;
	aSw.onTintColor = [UIColor colorWithRed:0.20 green:0.82 blue:0.46 alpha:1.0];
	aSw.transform = CGAffineTransformMakeScale(0.86, 0.86);
	[aSw addTarget:self action:selector forControlEvents:UIControlEventValueChanged];
	[aRow addSubview:aSw];

	[NSLayoutConstraint activateConstraints:@[
		[aLabel.leadingAnchor constraintEqualToAnchor:aRow.leadingAnchor constant:14.0f],
		[aLabel.centerYAnchor constraintEqualToAnchor:aRow.centerYAnchor],
		[aSw.trailingAnchor constraintEqualToAnchor:aRow.trailingAnchor constant:-12.0f],
		[aSw.centerYAnchor constraintEqualToAnchor:aRow.centerYAnchor],
	]];

	if (outSwitch != nullptr)
	{
		*outSwitch = aSw;
	}
	return aRow;
}

- (UIButton*)makeCapsuleButtonWithTitle:(NSString*)title tint:(UIColor*)tint action:(SEL)selector
{
	UIButton* aBtn = [UIButton buttonWithType:UIButtonTypeSystem];
	aBtn.translatesAutoresizingMaskIntoConstraints = NO;
	[aBtn setTitle:title forState:UIControlStateNormal];
	[aBtn setTitleColor:[UIColor colorWithWhite:1.0 alpha:0.96] forState:UIControlStateNormal];
	[aBtn setTitleColor:[UIColor colorWithWhite:1.0 alpha:0.35] forState:UIControlStateDisabled];
	aBtn.titleLabel.font = [UIFont systemFontOfSize:13.5 weight:UIFontWeightSemibold];
	aBtn.titleLabel.adjustsFontSizeToFitWidth = YES;
	aBtn.titleLabel.minimumScaleFactor = 0.82f;
	aBtn.backgroundColor = [tint colorWithAlphaComponent:0.26];
	aBtn.layer.cornerRadius = 17.0f;
	aBtn.layer.cornerCurve = kCACornerCurveContinuous;
	aBtn.layer.borderWidth = 0.75f;
	aBtn.layer.borderColor = [tint colorWithAlphaComponent:0.55].CGColor;
	[aBtn.heightAnchor constraintEqualToConstant:34.0f].active = YES;
	[aBtn addTarget:self action:selector forControlEvents:UIControlEventTouchUpInside];
	return aBtn;
}

- (UIView*)makeActionRowWithButtons:(NSArray<UIButton*>*)buttons
{
	UIView* aRow = [[UIView alloc] init];
	aRow.translatesAutoresizingMaskIntoConstraints = NO;

	UIStackView* aHStack = [[UIStackView alloc] initWithArrangedSubviews:buttons];
	aHStack.translatesAutoresizingMaskIntoConstraints = NO;
	aHStack.axis = UILayoutConstraintAxisHorizontal;
	aHStack.spacing = 8.0f;
	aHStack.distribution = UIStackViewDistributionFillEqually;
	[aRow addSubview:aHStack];

	[NSLayoutConstraint activateConstraints:@[
		[aHStack.topAnchor constraintEqualToAnchor:aRow.topAnchor constant:9.0f],
		[aHStack.bottomAnchor constraintEqualToAnchor:aRow.bottomAnchor constant:-9.0f],
		[aHStack.leadingAnchor constraintEqualToAnchor:aRow.leadingAnchor constant:12.0f],
		[aHStack.trailingAnchor constraintEqualToAnchor:aRow.trailingAnchor constant:-12.0f],
	]];

	return aRow;
}

- (UIView*)makeSpeedRow
{
	UIView* aRow = [[UIView alloc] init];
	aRow.translatesAutoresizingMaskIntoConstraints = NO;
	[aRow.heightAnchor constraintEqualToConstant:46.0f].active = YES;

	UILabel* aLabel = [[UILabel alloc] init];
	aLabel.translatesAutoresizingMaskIntoConstraints = NO;
	aLabel.text = @"游戏倍速";
	aLabel.textColor = [UIColor colorWithWhite:1.0 alpha:0.94];
	aLabel.font = [UIFont systemFontOfSize:14.5 weight:UIFontWeightMedium];
	[aRow addSubview:aLabel];

	self.speedSegment = [[UISegmentedControl alloc] initWithItems:@[@"1x", @"2x", @"3x", @"5x"]];
	self.speedSegment.translatesAutoresizingMaskIntoConstraints = NO;
	self.speedSegment.selectedSegmentIndex = 0;
	self.speedSegment.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.10];
	self.speedSegment.selectedSegmentTintColor = [UIColor colorWithRed:0.20 green:0.76 blue:0.46 alpha:0.85];
	[self.speedSegment setTitleTextAttributes:@{
		NSForegroundColorAttributeName: [UIColor colorWithWhite:1.0 alpha:0.78],
		NSFontAttributeName: [UIFont systemFontOfSize:13.0 weight:UIFontWeightMedium]
	} forState:UIControlStateNormal];
	[self.speedSegment setTitleTextAttributes:@{
		NSForegroundColorAttributeName: [UIColor whiteColor],
		NSFontAttributeName: [UIFont systemFontOfSize:13.0 weight:UIFontWeightBold]
	} forState:UIControlStateSelected];
	[self.speedSegment addTarget:self action:@selector(onSpeedChanged:) forControlEvents:UIControlEventValueChanged];
	[aRow addSubview:self.speedSegment];

	[NSLayoutConstraint activateConstraints:@[
		[aLabel.leadingAnchor constraintEqualToAnchor:aRow.leadingAnchor constant:14.0f],
		[aLabel.centerYAnchor constraintEqualToAnchor:aRow.centerYAnchor],
		[self.speedSegment.trailingAnchor constraintEqualToAnchor:aRow.trailingAnchor constant:-12.0f],
		[self.speedSegment.centerYAnchor constraintEqualToAnchor:aRow.centerYAnchor],
		[self.speedSegment.widthAnchor constraintEqualToConstant:176.0f],
		[self.speedSegment.heightAnchor constraintEqualToConstant:28.0f],
	]];

	return aRow;
}

- (void)populateSections
{
	// 1. 资源
	self.addSunButton = [self makeCapsuleButtonWithTitle:@"+1000 阳光"
													tint:[UIColor colorWithRed:0.98 green:0.78 blue:0.20 alpha:1.0]
												  action:@selector(onAddSunTapped)];
	UIView* aAutoCollectRow = [self makeSwitchRowWithTitle:@"自动收集阳光/金币"
													action:@selector(onAutoCollectChanged:)
												 outSwitch:&_autoCollectSwitch];
	[self.contentStack addArrangedSubview:[self makeSectionCardWithTitle:@"资源"
																	rows:@[
																		[self makeActionRowWithButtons:@[self.addSunButton]],
																		aAutoCollectRow
																	]]];

	// 2. 植物
	UIView* aNoCdRow = [self makeSwitchRowWithTitle:@"植物无冷却" action:@selector(onNoCooldownChanged:) outSwitch:&_noCooldownSwitch];
	UIView* aInvincibleRow = [self makeSwitchRowWithTitle:@"植物无敌" action:@selector(onInvincibleChanged:) outSwitch:&_invincibleSwitch];
	UIView* aFreePlantRow = [self makeSwitchRowWithTitle:@"自由叠种" action:@selector(onFreePlantChanged:) outSwitch:&_freePlantSwitch];
	UIView* aFastAtkRow = [self makeSwitchRowWithTitle:@"2.5倍攻速" action:@selector(onFastAttackChanged:) outSwitch:&_fastAttackSwitch];
	[self.contentStack addArrangedSubview:[self makeSectionCardWithTitle:@"植物"
																	rows:@[aNoCdRow, aInvincibleRow, aFreePlantRow, aFastAtkRow]]];

	// 3. 战斗
	UIView* aSpeedRow = [self makeSpeedRow];
	UIView* aFreezeRow = [self makeSwitchRowWithTitle:@"冻结僵尸" action:@selector(onFreezeZombiesChanged:) outSwitch:&_freezeZombiesSwitch];
	self.killAllButton = [self makeCapsuleButtonWithTitle:@"秒杀全场僵尸"
													 tint:[UIColor colorWithRed:0.96 green:0.32 blue:0.32 alpha:1.0]
												   action:@selector(onKillAllTapped)];
	self.restoreMowersButton = [self makeCapsuleButtonWithTitle:@"恢复小推车"
														   tint:[UIColor colorWithRed:0.26 green:0.78 blue:0.98 alpha:1.0]
														 action:@selector(onRestoreMowersTapped)];
	self.instantWinButton = [self makeCapsuleButtonWithTitle:@"直接过关"
														tint:[UIColor colorWithRed:0.24 green:0.86 blue:0.48 alpha:1.0]
													  action:@selector(onInstantWinTapped)];
	[self.contentStack addArrangedSubview:[self makeSectionCardWithTitle:@"战斗"
																	rows:@[
																		aSpeedRow,
																		aFreezeRow,
																		[self makeActionRowWithButtons:@[self.killAllButton, self.restoreMowersButton, self.instantWinButton]]
																	]]];

	// 4. 系统与显示
	UIView* aHapticsRow = [self makeSwitchRowWithTitle:@"触感震动" action:@selector(onHapticsChanged:) outSwitch:&_hapticsSwitch];
	UIView* aSharpenRow = [self makeSwitchRowWithTitle:@"画面锐化" action:@selector(onSharpenChanged:) outSwitch:&_sharpenSwitch];
	UIView* aUnlockAllRow = [self makeSwitchRowWithTitle:@"解锁全部模式" action:@selector(onUnlockAllChanged:) outSwitch:&_unlockAllSwitch];
	[self.contentStack addArrangedSubview:[self makeSectionCardWithTitle:@"系统与显示"
																	rows:@[aHapticsRow, aSharpenRow, aUnlockAllRow]]];
}

#pragma mark - Layout

- (void)layoutSubviews
{
	[super layoutSubviews];

	self.backdropView.frame = self.bounds;
	self.pillSheenLayer.frame = self.pillBlurView.bounds;

	UIEdgeInsets aSafe = self.safeAreaInsets;
	CGFloat aSafeW = MAX(280.0f, CGRectGetWidth(self.bounds) - aSafe.left - aSafe.right);
	CGFloat aSafeH = MAX(220.0f, CGRectGetHeight(self.bounds) - aSafe.top - aSafe.bottom);

	CGFloat aCardW = MIN(430.0f, aSafeW - 28.0f);
	CGFloat aCardH = MIN(336.0f, aSafeH - 22.0f);
	CGFloat aCardX = aSafe.left + (aSafeW - aCardW) * 0.5f;
	CGFloat aCardY = aSafe.top + (aSafeH - aCardH) * 0.5f;

	CGAffineTransform aSavedTransform = self.cardShadowView.transform;
	self.cardShadowView.transform = CGAffineTransformIdentity;
	self.cardShadowView.frame = CGRectMake(std::round(aCardX), std::round(aCardY), std::round(aCardW), std::round(aCardH));
	self.cardSheenLayer.frame = self.cardBlurView.bounds;
	self.cardShadowView.transform = aSavedTransform;
}

#pragma mark - State Sync

- (void)applyState:(const IOSModMenu::State&)state
{
	if (!state.mVisible)
	{
		if (self.expanded)
		{
			[self setExpandedState:NO animated:NO notify:YES];
		}
		if (!self.hidden)
		{
			self.hidden = YES;
		}
		return;
	}

	if (self.hidden)
	{
		self.hidden = NO;
		if (self.superview != nil)
		{
			[self.superview bringSubviewToFront:self];
		}
	}

	// Position the YXmod pill immediately to the left of the in-game top-right Menu button
	UIEdgeInsets aSafe = self.safeAreaInsets;
	CGFloat aBoundsW = CGRectGetWidth(self.bounds);
	CGFloat aBoundsH = CGRectGetHeight(self.bounds);
	if (aBoundsW > 0 && aBoundsH > 0)
	{
		const CGFloat aPillW = state.mHasActiveCheat ? 82.0f : 74.0f;
		CGFloat aPillH = 30.0f;
		CGFloat aPillX = aBoundsW - aSafe.right - aPillW - 96.0f;
		CGFloat aPillY = MAX(aSafe.top, 4.0f);

		if (state.mHasMenuBtnRect)
		{
			CGFloat aMenuVisTop = MAX(static_cast<CGFloat>(state.mMenuBtnTopWin), 0.0f);
			CGFloat aMenuVisBottom = static_cast<CGFloat>(state.mMenuBtnBottomWin);
			CGFloat aMenuVisH = MAX(24.0f, aMenuVisBottom - aMenuVisTop);
			aPillH = std::clamp<CGFloat>(aMenuVisH - 2.0, 28.0, 32.0);
			aPillX = static_cast<CGFloat>(state.mMenuBtnLeftWin) - aPillW - 8.0;
			aPillY = aMenuVisTop + (aMenuVisH - aPillH) * 0.5;
		}

		// Clamp strictly inside safe horizontal bounds and non-negative top edge
		CGFloat aMinX = aSafe.left + 8.0;
		CGFloat aMaxX = MAX(aMinX, aBoundsW - aSafe.right - aPillW - 8.0);
		aPillX = std::clamp<CGFloat>(aPillX, aMinX, aMaxX);
		aPillY = std::clamp<CGFloat>(aPillY, MAX(aSafe.top, 3.0), MAX(aSafe.top + 3.0, aBoundsH - aSafe.bottom - aPillH - 6.0));

		CGRect aTargetFrame = CGRectMake(std::round(aPillX), std::round(aPillY), std::round(aPillW), std::round(aPillH));
		if (!self.hasCachedPillLayout ||
			std::fabs(aTargetFrame.origin.x - self.cachedPillFrame.origin.x) > 0.5 ||
			std::fabs(aTargetFrame.origin.y - self.cachedPillFrame.origin.y) > 0.5 ||
			std::fabs(aTargetFrame.size.width - self.cachedPillFrame.size.width) > 0.5 ||
			std::fabs(aTargetFrame.size.height - self.cachedPillFrame.size.height) > 0.5)
		{
			self.cachedPillFrame = aTargetFrame;
			self.hasCachedPillLayout = YES;
			self.pillShadowView.frame = aTargetFrame;
			self.pillBlurView.layer.cornerRadius = aTargetFrame.size.height * 0.5f;
			self.pillSheenLayer.frame = self.pillBlurView.bounds;
			self.pillStatusDot.center = CGPointMake(11.0f, aTargetFrame.size.height * 0.5f);
		}
	}

	if (self.lastActiveCheat != state.mHasActiveCheat || !self.hasCachedPillLayout)
	{
		self.lastActiveCheat = state.mHasActiveCheat;
		self.pillStatusDot.hidden = !state.mHasActiveCheat;
		self.pillButton.contentEdgeInsets = state.mHasActiveCheat
			? UIEdgeInsetsMake(0, 12, 0, 2)
			: UIEdgeInsetsZero;
		self.pillBlurView.layer.borderColor = state.mHasActiveCheat
			? [UIColor colorWithRed:0.35 green:0.95 blue:0.56 alpha:0.65].CGColor
			: [UIColor colorWithWhite:1.0 alpha:0.34].CGColor;
	}

	// Sync control values only when changed so user interactions stay smooth
	if (self.autoCollectSwitch.isOn != state.mAutoCollect) [self.autoCollectSwitch setOn:state.mAutoCollect animated:NO];
	if (self.noCooldownSwitch.isOn != state.mNoCooldown) [self.noCooldownSwitch setOn:state.mNoCooldown animated:NO];
	if (self.invincibleSwitch.isOn != state.mInvinciblePlants) [self.invincibleSwitch setOn:state.mInvinciblePlants animated:NO];
	if (self.freePlantSwitch.isOn != state.mFreeOverlapPlanting) [self.freePlantSwitch setOn:state.mFreeOverlapPlanting animated:NO];
	if (self.fastAttackSwitch.isOn != state.mFastAttack) [self.fastAttackSwitch setOn:state.mFastAttack animated:NO];
	if (self.freezeZombiesSwitch.isOn != state.mFreezeZombies) [self.freezeZombiesSwitch setOn:state.mFreezeZombies animated:NO];
	if (self.hapticsSwitch.isOn != state.mHaptics) [self.hapticsSwitch setOn:state.mHaptics animated:NO];
	if (self.sharpenSwitch.isOn != state.mSharpen) [self.sharpenSwitch setOn:state.mSharpen animated:NO];
	if (self.unlockAllSwitch.isOn != state.mUnlockAll) [self.unlockAllSwitch setOn:state.mUnlockAll animated:NO];

	NSInteger aTargetSpeedIdx = SpeedToSegmentIndex(state.mSpeedMultiplier);
	if (self.speedSegment.selectedSegmentIndex != aTargetSpeedIdx)
	{
		self.speedSegment.selectedSegmentIndex = aTargetSpeedIdx;
	}

	if (self.lastBattleEnabled != state.mCanUseBattleActions)
	{
		self.lastBattleEnabled = state.mCanUseBattleActions;
		self.addSunButton.enabled = state.mCanUseBattleActions;
		self.killAllButton.enabled = state.mCanUseBattleActions;
		self.restoreMowersButton.enabled = state.mCanUseBattleActions;
		self.instantWinButton.enabled = state.mCanUseBattleActions;
		CGFloat aAlpha = state.mCanUseBattleActions ? 1.0f : 0.45f;
		self.addSunButton.alpha = aAlpha;
		self.killAllButton.alpha = aAlpha;
		self.restoreMowersButton.alpha = aAlpha;
		self.instantWinButton.alpha = aAlpha;
	}
}

- (void)setExpandedState:(BOOL)expanded animated:(BOOL)animated notify:(BOOL)notify
{
	if (self.expanded == expanded)
		return;

	self.expanded = expanded;
	if (notify && gExpandedCallback)
	{
		gExpandedCallback(expanded == YES);
	}

	if (expanded)
	{
		if (self.superview != nil)
		{
			[self.superview bringSubviewToFront:self];
		}
		[self setNeedsLayout];
		[self layoutIfNeeded];

		self.backdropView.hidden = NO;
		self.cardShadowView.hidden = NO;
		self.backdropView.alpha = 0.0f;
		self.cardShadowView.alpha = 0.0f;
		self.cardShadowView.transform = CGAffineTransformMakeScale(0.88f, 0.88f);

		if (animated)
		{
			[UIView animateWithDuration:0.30
								  delay:0.0
				 usingSpringWithDamping:0.84
				  initialSpringVelocity:0.60
								options:UIViewAnimationOptionAllowUserInteraction | UIViewAnimationOptionCurveEaseOut
							 animations:^{
								 self.backdropView.alpha = 1.0f;
								 self.cardShadowView.alpha = 1.0f;
								 self.cardShadowView.transform = CGAffineTransformIdentity;
							 }
							 completion:nil];
		}
		else
		{
			self.backdropView.alpha = 1.0f;
			self.cardShadowView.alpha = 1.0f;
			self.cardShadowView.transform = CGAffineTransformIdentity;
		}
	}
	else
	{
		if (animated)
		{
			[UIView animateWithDuration:0.18
								  delay:0.0
								options:UIViewAnimationOptionCurveEaseIn
							 animations:^{
								 self.backdropView.alpha = 0.0f;
								 self.cardShadowView.alpha = 0.0f;
								 self.cardShadowView.transform = CGAffineTransformMakeScale(0.92f, 0.92f);
							 }
							 completion:^(BOOL finished) {
								 if (!self.expanded)
								 {
									 self.backdropView.hidden = YES;
									 self.cardShadowView.hidden = YES;
									 self.cardShadowView.transform = CGAffineTransformIdentity;
								 }
							 }];
		}
		else
		{
			self.backdropView.alpha = 0.0f;
			self.cardShadowView.alpha = 0.0f;
			self.backdropView.hidden = YES;
			self.cardShadowView.hidden = YES;
			self.cardShadowView.transform = CGAffineTransformIdentity;
		}
	}
}

#pragma mark - Actions

- (void)dispatchAction:(IOSModMenu::ActionId)action intVal:(int)intVal floatVal:(float)floatVal
{
	if (gActionCallback)
	{
		gActionCallback(action, intVal, floatVal);
	}
}

- (void)onPillTapped
{
	[self setExpandedState:!self.expanded animated:YES notify:YES];
}

- (void)onCloseTapped
{
	[self setExpandedState:NO animated:YES notify:YES];
}

- (void)onBackdropTapped
{
	[self setExpandedState:NO animated:YES notify:YES];
}

- (void)onAddSunTapped
{
	[self dispatchAction:IOSModMenu::ActionId::ADD_SUN intVal:1000 floatVal:0.0f];
}

- (void)onAutoCollectChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_AUTO_COLLECT intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onNoCooldownChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_NO_COOLDOWN intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onInvincibleChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_INVINCIBLE_PLANTS intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onFreePlantChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_FREE_OVERLAP_PLANTING intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onFastAttackChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_FAST_ATTACK intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onSpeedChanged:(UISegmentedControl*)sender
{
	float aSpeed = SegmentIndexToSpeed(sender.selectedSegmentIndex);
	[self dispatchAction:IOSModMenu::ActionId::SET_SPEED_MULTIPLIER intVal:static_cast<int>(sender.selectedSegmentIndex) floatVal:aSpeed];
}

- (void)onFreezeZombiesChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_FREEZE_ZOMBIES intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onKillAllTapped
{
	[self dispatchAction:IOSModMenu::ActionId::KILL_ALL_ZOMBIES intVal:1 floatVal:0.0f];
}

- (void)onRestoreMowersTapped
{
	[self dispatchAction:IOSModMenu::ActionId::RESTORE_MOWERS intVal:1 floatVal:0.0f];
}

- (void)onInstantWinTapped
{
	[self setExpandedState:NO animated:YES notify:YES];
	[self dispatchAction:IOSModMenu::ActionId::INSTANT_WIN intVal:1 floatVal:0.0f];
}

- (void)onHapticsChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_HAPTICS intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onSharpenChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_SHARPEN intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onUnlockAllChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_UNLOCK_ALL intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

@end

// ============================================================================
// C++ Bridge Entrypoints
// ============================================================================
namespace IOSModMenu
{

static void EnsureOverlayAttached()
{
	if (gOverlayView != nil && gOverlayView.superview != nil)
		return;

	UIWindow* aWindow = ResolveHostWindow(gSDLWindow);
	if (aWindow == nil)
		return;

	UIView* aHostView = aWindow.rootViewController.view ?: aWindow;
	if (gOverlayView == nil)
	{
		gOverlayView = [[YXModOverlayView alloc] initWithFrame:aHostView.bounds];
	}
	else
	{
		gOverlayView.frame = aHostView.bounds;
	}

	if (gOverlayView.superview != aHostView)
	{
		[gOverlayView removeFromSuperview];
		[aHostView addSubview:gOverlayView];
	}
}

void Init(SDL_Window* theWindow, ActionCallback theActionCallback, ExpandedCallback theExpandedCallback)
{
	gSDLWindow = theWindow;
	gActionCallback = std::move(theActionCallback);
	gExpandedCallback = std::move(theExpandedCallback);

	if ([NSThread isMainThread])
	{
		EnsureOverlayAttached();
	}
	else
	{
		dispatch_async(dispatch_get_main_queue(), ^{
			EnsureOverlayAttached();
		});
	}
}

void Shutdown()
{
	gActionCallback = nullptr;
	gExpandedCallback = nullptr;
	gSDLWindow = nullptr;

	auto aCleanup = ^{
		if (gOverlayView != nil)
		{
			[gOverlayView removeFromSuperview];
			gOverlayView = nil;
		}
	};

	if ([NSThread isMainThread])
		aCleanup();
	else
		dispatch_async(dispatch_get_main_queue(), aCleanup);
}

void SyncState(const State& theState)
{
	State aCopy = theState;
	auto aApply = ^{
		EnsureOverlayAttached();
		if (gOverlayView != nil)
		{
			[gOverlayView applyState:aCopy];
		}
	};

	if ([NSThread isMainThread])
		aApply();
	else
		dispatch_async(dispatch_get_main_queue(), aApply);
}

void SetExpanded(bool theExpanded)
{
	BOOL aTarget = theExpanded ? YES : NO;
	auto aApply = ^{
		if (gOverlayView != nil)
		{
			[gOverlayView setExpandedState:aTarget animated:YES notify:NO];
		}
	};

	if ([NSThread isMainThread])
		aApply();
	else
		dispatch_async(dispatch_get_main_queue(), aApply);
}

} // namespace IOSModMenu

#endif // defined(__APPLE__) && TARGET_OS_IOS
