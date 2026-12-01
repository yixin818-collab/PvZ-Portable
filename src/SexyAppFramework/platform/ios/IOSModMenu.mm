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

#include "Resources.h"
#include "SexyAppBase.h"
#include "graphics/MemoryImage.h"

#import <UIKit/UIKit.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreGraphics/CoreGraphics.h>
#include <algorithm>
#include <cmath>
#include <cstdint>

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

UIImage* CreateUIImageFromSexyImage(Sexy::Image* theImage)
{
	if (theImage == nullptr || theImage->mWidth <= 0 || theImage->mHeight <= 0)
		return nil;

	Sexy::MemoryImage* aMemImage = dynamic_cast<Sexy::MemoryImage*>(theImage);
	if (aMemImage == nullptr)
		return nil;

	const int aWidth = aMemImage->mWidth;
	const int aHeight = aMemImage->mHeight;
	if (aWidth <= 0 || aHeight <= 0 || aWidth > 4096 || aHeight > 4096)
		return nil;

	// Prefer direct non-mutating reads from mBits or palletized table first;
	// only fall back to GetBits() if pixels were previously purged.
	const bool aWasPurged = (aMemImage->mBits == nullptr && aMemImage->mPurgeBits);
	const uint32_t* aDirectBits = aMemImage->mBits.get();
	const uint32_t* aColorTable = aMemImage->mColorTable.get();
	const uint8_t* aColorIndices = aMemImage->mColorIndices.get();

	if (aDirectBits == nullptr && (aColorTable == nullptr || aColorIndices == nullptr))
	{
		aDirectBits = aMemImage->GetBits();
	}

	if (aDirectBits == nullptr && (aColorTable == nullptr || aColorIndices == nullptr))
		return nil;

	CGColorSpaceRef aColorSpace = CGColorSpaceCreateDeviceRGB();
	if (aColorSpace == nullptr)
		return nil;

	const CGBitmapInfo aBitmapInfo = static_cast<CGBitmapInfo>(
		static_cast<uint32_t>(kCGImageAlphaPremultipliedLast) |
		static_cast<uint32_t>(kCGBitmapByteOrder32Big));
	CGContextRef aCtx = CGBitmapContextCreate(
		nullptr,
		static_cast<size_t>(aWidth),
		static_cast<size_t>(aHeight),
		8,
		static_cast<size_t>(aWidth) * 4,
		aColorSpace,
		aBitmapInfo);
	CGColorSpaceRelease(aColorSpace);

	if (aCtx == nullptr)
		return nil;

	uint8_t* aDstBase = static_cast<uint8_t*>(CGBitmapContextGetData(aCtx));
	const size_t aDstBytesPerRow = CGBitmapContextGetBytesPerRow(aCtx);
	if (aDstBase == nullptr)
	{
		CGContextRelease(aCtx);
		return nil;
	}

	bool aHasVisiblePixel = false;
	for (int y = 0; y < aHeight; ++y)
	{
		uint8_t* aDstRow = aDstBase + static_cast<size_t>(y) * aDstBytesPerRow;
		const size_t aRowOffset = static_cast<size_t>(y) * static_cast<size_t>(aWidth);
		for (int x = 0; x < aWidth; ++x)
		{
			const size_t aIdx = aRowOffset + static_cast<size_t>(x);
			const uint32_t aArgb = (aDirectBits != nullptr)
				? aDirectBits[aIdx]
				: aColorTable[aColorIndices[aIdx]];

			const uint32_t a = (aArgb >> 24) & 0xFFu;
			const uint32_t r = (aArgb >> 16) & 0xFFu;
			const uint32_t g = (aArgb >> 8) & 0xFFu;
			const uint32_t b = aArgb & 0xFFu;

			if (a > 0)
			{
				aHasVisiblePixel = true;
			}

			aDstRow[x * 4 + 0] = static_cast<uint8_t>((r * a + 127u) / 255u);
			aDstRow[x * 4 + 1] = static_cast<uint8_t>((g * a + 127u) / 255u);
			aDstRow[x * 4 + 2] = static_cast<uint8_t>((b * a + 127u) / 255u);
			aDstRow[x * 4 + 3] = static_cast<uint8_t>(a);
		}
	}

	if (aWasPurged && aMemImage->mRenderData != nullptr)
	{
		aMemImage->PurgeBits();
	}

	if (!aHasVisiblePixel)
	{
		CGContextRelease(aCtx);
		return nil;
	}

	CGImageRef aCGImage = CGBitmapContextCreateImage(aCtx);
	CGContextRelease(aCtx);
	if (aCGImage == nullptr)
		return nil;

	UIImage* aImage = [UIImage imageWithCGImage:aCGImage scale:1.0 orientation:UIImageOrientationUp];
	CGImageRelease(aCGImage);
	return aImage;
}

UIImage* RenderStoneThreeSliceImage(
	UIImage* theLeft,
	UIImage* theMiddle,
	UIImage* theRight,
	CGSize theSize,
	CGFloat theScale)
{
	if (theLeft == nil || theMiddle == nil || theRight == nil)
		return nil;
	if (theSize.width < 4.0 || theSize.height < 4.0)
		return nil;

	const CGFloat aScale = (theScale > 0.0) ? theScale : 2.0;
	const CGFloat aTargetW = theSize.width;
	const CGFloat aTargetH = theSize.height;

	const CGSize aLeftSrc = theLeft.size;
	const CGSize aMidSrc = theMiddle.size;
	const CGSize aRightSrc = theRight.size;
	if (aLeftSrc.width <= 0.0 || aLeftSrc.height <= 0.0 ||
		aMidSrc.width <= 0.0 || aMidSrc.height <= 0.0 ||
		aRightSrc.width <= 0.0 || aRightSrc.height <= 0.0)
	{
		return nil;
	}

	// Match DrawStoneButton's 3-slice stone layout while preserving end-cap proportions.
	CGFloat aCapL = aLeftSrc.width * (aTargetH / aLeftSrc.height);
	CGFloat aCapR = aRightSrc.width * (aTargetH / aRightSrc.height);
	const CGFloat aMaxCaps = aTargetW * 0.82;
	if ((aCapL + aCapR) > aMaxCaps && (aCapL + aCapR) > 0.0)
	{
		const CGFloat aRatio = aMaxCaps / (aCapL + aCapR);
		aCapL *= aRatio;
		aCapR *= aRatio;
	}

	// Snap slice seams to physical pixel boundaries to avoid hairline gaps.
	aCapL = std::round(aCapL * aScale) / aScale;
	aCapR = std::round(aCapR * aScale) / aScale;
	const CGFloat aMidX = aCapL;
	const CGFloat aMidW = MAX(0.0, aTargetW - aCapL - aCapR);
	const CGFloat aRightX = aCapL + aMidW;

	UIGraphicsImageRendererFormat* aFmt = [UIGraphicsImageRendererFormat preferredFormat];
	aFmt.scale = aScale;
	aFmt.opaque = NO;

	UIGraphicsImageRenderer* aRenderer = [[UIGraphicsImageRenderer alloc] initWithSize:theSize format:aFmt];
	return [aRenderer imageWithActions:^(UIGraphicsImageRendererContext* ctx) {
		CGContextRef aCG = ctx.CGContext;
		CGContextSetInterpolationQuality(aCG, kCGInterpolationHigh);

		[theLeft drawInRect:CGRectMake(0.0, 0.0, aCapL, aTargetH)];

		if (aMidW > 0.0)
		{
			CGContextSaveGState(aCG);
			CGContextClipToRect(aCG, CGRectMake(aMidX, 0.0, aMidW, aTargetH));

			CGFloat aTileW = aMidSrc.width * (aTargetH / aMidSrc.height);
			aTileW = MAX(1.0 / aScale, std::round(aTileW * aScale) / aScale);
			for (CGFloat x = aMidX; x < aRightX; x += aTileW)
			{
				[theMiddle drawInRect:CGRectMake(x, 0.0, aTileW, aTargetH)];
			}
			CGContextRestoreGState(aCG);
		}

		[theRight drawInRect:CGRectMake(aRightX, 0.0, aCapR, aTargetH)];
	}];
}

UIImage* RenderStoneFallbackImage(CGSize theSize, BOOL isHighlighted, CGFloat theScale)
{
	if (theSize.width < 4.0 || theSize.height < 4.0)
		return nil;

	const CGFloat aScale = (theScale > 0.0) ? theScale : 2.0;
	UIGraphicsImageRendererFormat* aFmt = [UIGraphicsImageRendererFormat preferredFormat];
	aFmt.scale = aScale;
	aFmt.opaque = NO;

	UIGraphicsImageRenderer* aRenderer = [[UIGraphicsImageRenderer alloc] initWithSize:theSize format:aFmt];
	return [aRenderer imageWithActions:^(UIGraphicsImageRendererContext* ctx) {
		CGContextRef aCG = ctx.CGContext;
		const CGRect aOuterRect = CGRectInset(CGRectMake(0.0, 0.0, theSize.width, theSize.height), 0.75, 0.75);
		const CGFloat aCornerRadius = 4.5;
		UIBezierPath* aOuterPath = [UIBezierPath bezierPathWithRoundedRect:aOuterRect cornerRadius:aCornerRadius];

		CGContextSaveGState(aCG);
		[aOuterPath addClip];

		// Carved slate stone gradient (raised normal vs sunken highlighted)
		CGColorSpaceRef aColorSpace = CGColorSpaceCreateDeviceRGB();
		if (aColorSpace != nullptr)
		{
			NSArray* aColors = isHighlighted
				? @[
					(id)[UIColor colorWithRed:0.26 green:0.28 blue:0.31 alpha:1.0].CGColor,
					(id)[UIColor colorWithRed:0.34 green:0.36 blue:0.40 alpha:1.0].CGColor,
					(id)[UIColor colorWithRed:0.41 green:0.44 blue:0.48 alpha:1.0].CGColor
				]
				: @[
					(id)[UIColor colorWithRed:0.58 green:0.60 blue:0.64 alpha:1.0].CGColor,
					(id)[UIColor colorWithRed:0.44 green:0.46 blue:0.50 alpha:1.0].CGColor,
					(id)[UIColor colorWithRed:0.30 green:0.32 blue:0.36 alpha:1.0].CGColor
				];
			const CGFloat aLocs[3] = { 0.0, 0.52, 1.0 };
			CGGradientRef aGrad = CGGradientCreateWithColors(aColorSpace, (__bridge CFArrayRef)aColors, aLocs);
			if (aGrad != nullptr)
			{
				CGContextDrawLinearGradient(
					aCG,
					aGrad,
					CGPointMake(0.0, CGRectGetMinY(aOuterRect)),
					CGPointMake(0.0, CGRectGetMaxY(aOuterRect)),
					0);
				CGGradientRelease(aGrad);
			}
			CGColorSpaceRelease(aColorSpace);
		}

		// Subtle horizontal stone texture sheen
		[[UIColor colorWithWhite:(isHighlighted ? 0.0 : 1.0) alpha:0.06] setFill];
		CGContextFillRect(aCG, CGRectMake(aOuterRect.origin.x, aOuterRect.origin.y + 3.0, aOuterRect.size.width, aOuterRect.size.height * 0.34));

		// Subtle carved 3-piece vertical seam notches near left & right caps
		const CGFloat aSeamInset = MIN(12.0, aOuterRect.size.width * 0.18);
		const CGFloat aSeamYs0 = CGRectGetMinY(aOuterRect) + 3.0;
		const CGFloat aSeamYs1 = CGRectGetMaxY(aOuterRect) - 3.0;
		CGContextSetLineWidth(aCG, 0.75);
		[[UIColor colorWithWhite:0.0 alpha:0.18] setStroke];
		CGContextMoveToPoint(aCG, CGRectGetMinX(aOuterRect) + aSeamInset, aSeamYs0);
		CGContextAddLineToPoint(aCG, CGRectGetMinX(aOuterRect) + aSeamInset, aSeamYs1);
		CGContextMoveToPoint(aCG, CGRectGetMaxX(aOuterRect) - aSeamInset, aSeamYs0);
		CGContextAddLineToPoint(aCG, CGRectGetMaxX(aOuterRect) - aSeamInset, aSeamYs1);
		CGContextStrokePath(aCG);

		// Inner chiseled 3D bevels (top-left light & bottom-right shadow in normal; inverted when pressed)
		const CGRect aBevelRect = CGRectInset(aOuterRect, 1.25, 1.25);
		UIColor* aTopLeftColor = isHighlighted
			? [UIColor colorWithRed:0.12 green:0.13 blue:0.16 alpha:0.88]
			: [UIColor colorWithRed:0.78 green:0.80 blue:0.85 alpha:0.78];
		UIColor* aBottomRightColor = isHighlighted
			? [UIColor colorWithRed:0.56 green:0.59 blue:0.64 alpha:0.45]
			: [UIColor colorWithRed:0.14 green:0.16 blue:0.19 alpha:0.88];

		CGContextSetLineWidth(aCG, isHighlighted ? 1.75 : 1.35);
		[aTopLeftColor setStroke];
		CGContextMoveToPoint(aCG, CGRectGetMinX(aBevelRect), CGRectGetMaxY(aBevelRect) - 2.0);
		CGContextAddLineToPoint(aCG, CGRectGetMinX(aBevelRect), CGRectGetMinY(aBevelRect) + 2.0);
		CGContextAddLineToPoint(aCG, CGRectGetMaxX(aBevelRect) - 2.0, CGRectGetMinY(aBevelRect) + 2.0);
		CGContextStrokePath(aCG);

		CGContextSetLineWidth(aCG, isHighlighted ? 1.15 : 1.75);
		[aBottomRightColor setStroke];
		CGContextMoveToPoint(aCG, CGRectGetMaxX(aBevelRect), CGRectGetMinY(aBevelRect) + 2.0);
		CGContextAddLineToPoint(aCG, CGRectGetMaxX(aBevelRect), CGRectGetMaxY(aBevelRect) - 1.5);
		CGContextAddLineToPoint(aCG, CGRectGetMinX(aBevelRect) + 1.5, CGRectGetMaxY(aBevelRect) - 1.5);
		CGContextStrokePath(aCG);

		CGContextRestoreGState(aCG);

		// Crisp dark outer carved stone rim
		[[UIColor colorWithRed:0.09 green:0.10 blue:0.12 alpha:0.96] setStroke];
		aOuterPath.lineWidth = 1.5;
		[aOuterPath stroke];
	}];
}

UIFont* ResolveStoneButtonFont(CGFloat thePointSize)
{
	NSArray<NSString*>* aPreferredFontNames = @[
		@"DwarvenTodcraft",
		@"DwarvenTodcraft-Bold",
		@"BrianneTod",
		@"AvenirNext-Heavy",
		@"ArialRoundedMTBold"
	];
	for (NSString* aName in aPreferredFontNames)
	{
		UIFont* aFont = [UIFont fontWithName:aName size:thePointSize];
		if (aFont != nil)
			return aFont;
	}

	UIFont* aBase = [UIFont systemFontOfSize:thePointSize weight:UIFontWeightHeavy];
	UIFontDescriptor* aRoundedDesc = [aBase.fontDescriptor fontDescriptorWithDesign:UIFontDescriptorSystemDesignRounded];
	if (aRoundedDesc != nil)
	{
		return [UIFont fontWithDescriptor:aRoundedDesc size:thePointSize];
	}
	return aBase;
}

NSAttributedString* MakeStoneButtonTitle(NSString* theTitle, BOOL isHighlighted, BOOL hasActiveCheat)
{
	UIFont* aFont = ResolveStoneButtonFont(13.0);

	// Match PvZ FONT_DWARVENTODCRAFT18GREENINSET (normal) & BRIGHTGREENINSET (highlighted)
	UIColor* aFillColor = nil;
	if (isHighlighted)
	{
		aFillColor = [UIColor colorWithRed:0.46 green:1.00 blue:0.38 alpha:1.0];
	}
	else if (hasActiveCheat)
	{
		aFillColor = [UIColor colorWithRed:0.34 green:0.98 blue:0.34 alpha:1.0];
	}
	else
	{
		aFillColor = [UIColor colorWithRed:0.22 green:0.89 blue:0.24 alpha:1.0];
	}

	UIColor* aStrokeColor = isHighlighted
		? [UIColor colorWithRed:0.04 green:0.16 blue:0.04 alpha:1.0]
		: [UIColor colorWithRed:0.03 green:0.12 blue:0.03 alpha:1.0];

	NSShadow* aShadow = [[NSShadow alloc] init];
	aShadow.shadowColor = [UIColor colorWithRed:0.02 green:0.08 blue:0.02 alpha:0.92];
	aShadow.shadowOffset = isHighlighted ? CGSizeMake(0.0, 0.5) : CGSizeMake(0.0, 1.2);
	aShadow.shadowBlurRadius = isHighlighted ? 0.8 : 1.2;

	NSMutableParagraphStyle* aPara = [[NSMutableParagraphStyle alloc] init];
	aPara.alignment = NSTextAlignmentCenter;
	aPara.lineBreakMode = NSLineBreakByClipping;

	NSDictionary<NSAttributedStringKey, id>* aAttrs = @{
		NSFontAttributeName: aFont,
		NSForegroundColorAttributeName: aFillColor,
		NSStrokeColorAttributeName: aStrokeColor,
		NSStrokeWidthAttributeName: @(-5.0),
		NSShadowAttributeName: aShadow,
		NSParagraphStyleAttributeName: aPara,
	};

	return [[NSAttributedString alloc] initWithString:(theTitle ?: @"") attributes:aAttrs];
}

// Mode: 0 = disabled (muted gray), 1 = enabled 1.0x (PvZ green), 2 = enabled & zoomed (bright gold-orange)
NSAttributedString* MakeStoneQuickButtonTitle(NSString* theTitle, BOOL isHighlighted, NSInteger theMode)
{
	UIFont* aFont = ResolveStoneButtonFont(12.0);

	UIColor* aFillColor = nil;
	UIColor* aStrokeColor = nil;
	UIColor* aShadowColor = nil;
	if (theMode == 2)
	{
		aFillColor = isHighlighted
			? [UIColor colorWithRed:1.00 green:0.90 blue:0.46 alpha:1.0]
			: [UIColor colorWithRed:1.00 green:0.78 blue:0.20 alpha:1.0];
		aStrokeColor = [UIColor colorWithRed:0.24 green:0.10 blue:0.02 alpha:1.0];
		aShadowColor = [UIColor colorWithRed:0.16 green:0.06 blue:0.01 alpha:0.92];
	}
	else if (theMode == 1)
	{
		aFillColor = isHighlighted
			? [UIColor colorWithRed:0.46 green:1.00 blue:0.38 alpha:1.0]
			: [UIColor colorWithRed:0.28 green:0.94 blue:0.30 alpha:1.0];
		aStrokeColor = [UIColor colorWithRed:0.03 green:0.13 blue:0.03 alpha:1.0];
		aShadowColor = [UIColor colorWithRed:0.02 green:0.08 blue:0.02 alpha:0.92];
	}
	else
	{
		aFillColor = isHighlighted
			? [UIColor colorWithRed:0.86 green:0.88 blue:0.91 alpha:1.0]
			: [UIColor colorWithRed:0.74 green:0.76 blue:0.80 alpha:1.0];
		aStrokeColor = [UIColor colorWithRed:0.12 green:0.13 blue:0.16 alpha:1.0];
		aShadowColor = [UIColor colorWithRed:0.06 green:0.07 blue:0.09 alpha:0.88];
	}

	NSShadow* aShadow = [[NSShadow alloc] init];
	aShadow.shadowColor = aShadowColor;
	aShadow.shadowOffset = isHighlighted ? CGSizeMake(0.0, 0.5) : CGSizeMake(0.0, 1.1);
	aShadow.shadowBlurRadius = isHighlighted ? 0.8 : 1.1;

	NSMutableParagraphStyle* aPara = [[NSMutableParagraphStyle alloc] init];
	aPara.alignment = NSTextAlignmentCenter;
	aPara.lineBreakMode = NSLineBreakByClipping;

	NSDictionary<NSAttributedStringKey, id>* aAttrs = @{
		NSFontAttributeName: aFont,
		NSForegroundColorAttributeName: aFillColor,
		NSStrokeColorAttributeName: aStrokeColor,
		NSStrokeWidthAttributeName: @(-4.8),
		NSShadowAttributeName: aShadow,
		NSParagraphStyleAttributeName: aPara,
	};

	return [[NSAttributedString alloc] initWithString:(theTitle ?: @"") attributes:aAttrs];
}

} // namespace

// ============================================================================
// PvZ Stone Entry Button with authentic 1pt down-right press offset
// ============================================================================
@interface YXStoneEntryButton : UIButton

@property (nonatomic, assign) UIEdgeInsets baseTitleInsets;
@property (nonatomic, weak) UIView* statusDotView;
@property (nonatomic, assign) CGPoint baseStatusDotCenter;

@end

@implementation YXStoneEntryButton

- (void)setBaseTitleInsets:(UIEdgeInsets)baseTitleInsets
{
	if (!UIEdgeInsetsEqualToEdgeInsets(_baseTitleInsets, baseTitleInsets))
	{
		_baseTitleInsets = baseTitleInsets;
		[self setNeedsLayout];
	}
}

- (void)setBaseStatusDotCenter:(CGPoint)baseStatusDotCenter
{
	_baseStatusDotCenter = baseStatusDotCenter;
	[self syncStatusDotPosition];
}

- (void)setHighlighted:(BOOL)highlighted
{
	BOOL aChanged = (self.isHighlighted != highlighted);
	[super setHighlighted:highlighted];
	if (aChanged)
	{
		[self syncStatusDotPosition];
		[self setNeedsLayout];
		[self layoutIfNeeded];
	}
}

- (void)syncStatusDotPosition
{
	if (self.statusDotView == nil)
		return;
	CGFloat aDelta = self.isHighlighted ? 1.0 : 0.0;
	self.statusDotView.center = CGPointMake(
		self.baseStatusDotCenter.x + aDelta,
		self.baseStatusDotCenter.y + aDelta);
}

- (CGRect)titleRectForContentRect:(CGRect)contentRect
{
	CGRect aInsetRect = UIEdgeInsetsInsetRect(contentRect, self.baseTitleInsets);
	CGRect aRect = [super titleRectForContentRect:aInsetRect];
	if (self.isHighlighted)
	{
		aRect.origin.x += 1.0;
		aRect.origin.y += 1.0;
	}
	return aRect;
}

@end

// ============================================================================
// Liquid Glass Container View with strict touch pass-through when collapsed
// ============================================================================
@interface YXModOverlayView : UIView

@property (nonatomic, assign) BOOL expanded;
@property (nonatomic, strong) UIView* pillShadowView;
@property (nonatomic, strong) UIView* pillStatusDot;
@property (nonatomic, strong) YXStoneEntryButton* pillButton;

@property (nonatomic, strong) UIView* camBtnShadowView;
@property (nonatomic, strong) YXStoneEntryButton* camQuickButton;

@property (nonatomic, strong) UIImage* stoneLeftNormal;
@property (nonatomic, strong) UIImage* stoneMiddleNormal;
@property (nonatomic, strong) UIImage* stoneRightNormal;
@property (nonatomic, strong) UIImage* stoneLeftDown;
@property (nonatomic, strong) UIImage* stoneMiddleDown;
@property (nonatomic, strong) UIImage* stoneRightDown;
@property (nonatomic, assign) BOOL stoneTexturesLoaded;
@property (nonatomic, assign) BOOL usingStoneTextures;
@property (nonatomic, assign) CGSize cachedStoneBgSize;
@property (nonatomic, assign) CGFloat cachedStoneBgScale;
@property (nonatomic, assign) BOOL usingCamStoneTextures;
@property (nonatomic, assign) CGSize cachedCamBgSize;
@property (nonatomic, assign) CGFloat cachedCamBgScale;
@property (nonatomic, strong) NSTimer* stoneTextureRefreshTimer;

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
@property (nonatomic, strong) UISwitch* pauseNaturalSpawningSwitch;
@property (nonatomic, strong) UISwitch* hapticsSwitch;
@property (nonatomic, strong) UISwitch* sharpenSwitch;
@property (nonatomic, strong) UISwitch* zombieHealthBarsSwitch;
@property (nonatomic, strong) UISwitch* damageNumbersSwitch;
@property (nonatomic, strong) UISwitch* freeCameraSwitch;
@property (nonatomic, strong) UISwitch* unlockAllSwitch;
@property (nonatomic, strong) UISegmentedControl* speedSegment;
@property (nonatomic, strong) UISegmentedControl* sandboxRowSegment;
@property (nonatomic, strong) NSArray<UIButton*>* sandboxZombieButtons;
@property (nonatomic, assign) NSInteger selectedSandboxZombieIndex;

@property (nonatomic, strong) UIButton* addSunButton;
@property (nonatomic, strong) UIButton* killAllButton;
@property (nonatomic, strong) UIButton* restoreMowersButton;
@property (nonatomic, strong) UIButton* instantWinButton;
@property (nonatomic, strong) UIButton* unlockAllSaveButton;
@property (nonatomic, strong) UIButton* sandboxSpawnOneButton;
@property (nonatomic, strong) UIButton* sandboxSpawnAllRowsButton;
@property (nonatomic, strong) UIButton* sandboxClearZombiesButton;

@property (nonatomic, assign) BOOL hasCachedPillLayout;
@property (nonatomic, assign) CGRect cachedPillFrame;
@property (nonatomic, assign) BOOL hasCachedCamLayout;
@property (nonatomic, assign) CGRect cachedCamFrame;
@property (nonatomic, assign) BOOL hasAppliedActiveStyle;
@property (nonatomic, assign) BOOL lastActiveCheat;
@property (nonatomic, assign) BOOL hasAppliedCamStyle;
@property (nonatomic, assign) NSInteger lastCamVisualMode;
@property (nonatomic, assign) BOOL lastShowCamButton;
@property (nonatomic, assign) BOOL camLongPressConsumed;
@property (nonatomic, assign) BOOL lastBattleEnabled;

- (void)applyState:(const IOSModMenu::State&)state;
- (void)setExpandedState:(BOOL)expanded animated:(BOOL)animated notify:(BOOL)notify;
- (void)invalidateTextureRefreshTimer;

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

- (void)dealloc
{
	[self invalidateTextureRefreshTimer];
}

- (void)invalidateTextureRefreshTimer
{
	if (self.stoneTextureRefreshTimer != nil)
	{
		[self.stoneTextureRefreshTimer invalidate];
		self.stoneTextureRefreshTimer = nil;
	}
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

	// Collapsed: ONLY allow touches inside YXmod or the battle free-camera quick button;
	// everything else passes 100% through to SDL.
	if (!self.pillShadowView.hidden && self.pillShadowView.alpha >= 0.01)
	{
		CGPoint aLocal = [self convertPoint:point toView:self.pillShadowView];
		if ([self.pillShadowView pointInside:aLocal withEvent:event])
		{
			return [self.pillShadowView hitTest:aLocal withEvent:event];
		}
	}

	if (self.camBtnShadowView != nil && !self.camBtnShadowView.hidden && self.camBtnShadowView.alpha >= 0.01)
	{
		CGPoint aLocal = [self convertPoint:point toView:self.camBtnShadowView];
		if ([self.camBtnShadowView pointInside:aLocal withEvent:event])
		{
			return [self.camBtnShadowView hitTest:aLocal withEvent:event];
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
		if ([self.pillShadowView pointInside:aLocal withEvent:event])
		{
			return YES;
		}
	}

	if (self.camBtnShadowView != nil && !self.camBtnShadowView.hidden && self.camBtnShadowView.alpha >= 0.01)
	{
		CGPoint aLocal = [self convertPoint:point toView:self.camBtnShadowView];
		if ([self.camBtnShadowView pointInside:aLocal withEvent:event])
		{
			return YES;
		}
	}

	return NO;
}

#pragma mark - PvZ Stone Entry Button Construction & Texture Refresh

- (BOOL)tryLoadStoneButtonTextures
{
	if (self.stoneTexturesLoaded)
		return YES;

	if (Sexy::gSexyAppBase == nullptr || !Sexy::gSexyAppBase->mLoadingThreadCompleted.load())
		return NO;

	if (Sexy::IMAGE_BUTTON_LEFT == nullptr ||
		Sexy::IMAGE_BUTTON_MIDDLE == nullptr ||
		Sexy::IMAGE_BUTTON_RIGHT == nullptr ||
		Sexy::IMAGE_BUTTON_DOWN_LEFT == nullptr ||
		Sexy::IMAGE_BUTTON_DOWN_MIDDLE == nullptr ||
		Sexy::IMAGE_BUTTON_DOWN_RIGHT == nullptr)
	{
		return NO;
	}

	UIImage* aLeft = CreateUIImageFromSexyImage(Sexy::IMAGE_BUTTON_LEFT);
	UIImage* aMid = CreateUIImageFromSexyImage(Sexy::IMAGE_BUTTON_MIDDLE);
	UIImage* aRight = CreateUIImageFromSexyImage(Sexy::IMAGE_BUTTON_RIGHT);
	UIImage* aDownLeft = CreateUIImageFromSexyImage(Sexy::IMAGE_BUTTON_DOWN_LEFT);
	UIImage* aDownMid = CreateUIImageFromSexyImage(Sexy::IMAGE_BUTTON_DOWN_MIDDLE);
	UIImage* aDownRight = CreateUIImageFromSexyImage(Sexy::IMAGE_BUTTON_DOWN_RIGHT);

	if (aLeft == nil || aMid == nil || aRight == nil ||
		aDownLeft == nil || aDownMid == nil || aDownRight == nil)
	{
		return NO;
	}

	self.stoneLeftNormal = aLeft;
	self.stoneMiddleNormal = aMid;
	self.stoneRightNormal = aRight;
	self.stoneLeftDown = aDownLeft;
	self.stoneMiddleDown = aDownMid;
	self.stoneRightDown = aDownRight;
	self.stoneTexturesLoaded = YES;
	[self invalidateTextureRefreshTimer];
	return YES;
}

- (void)scheduleStoneTextureRefreshIfNeeded
{
	if (self.stoneTexturesLoaded || self.stoneTextureRefreshTimer != nil)
		return;

	__weak YXModOverlayView* aWeakSelf = self;
	self.stoneTextureRefreshTimer = [NSTimer scheduledTimerWithTimeInterval:0.25
																	repeats:YES
																	  block:^(NSTimer* timer) {
		YXModOverlayView* aStrongSelf = aWeakSelf;
		if (aStrongSelf == nil)
		{
			[timer invalidate];
			return;
		}
		if ([aStrongSelf tryLoadStoneButtonTextures])
		{
			[aStrongSelf refreshStoneButtonBackgroundIfNeededForce:YES];
		}
	}];
}

- (void)refreshStoneButtonBackgroundIfNeededForce:(BOOL)force
{
	CGFloat aScale = self.traitCollection.displayScale;
	if (aScale <= 0.0)
	{
		aScale = 2.0;
	}

	if (self.pillButton != nil)
	{
		CGSize aSize = self.pillShadowView.bounds.size;
		if (aSize.width >= 4.0 && aSize.height >= 4.0)
		{
			BOOL aSizeChanged = (std::fabs(aSize.width - self.cachedStoneBgSize.width) > 0.25 ||
				std::fabs(aSize.height - self.cachedStoneBgSize.height) > 0.25);
			BOOL aScaleChanged = (std::fabs(aScale - self.cachedStoneBgScale) > 0.05);
			BOOL aTextureStateChanged = (self.usingStoneTextures != self.stoneTexturesLoaded);

			if (force || aSizeChanged || aScaleChanged || aTextureStateChanged)
			{
				UIImage* aNormalBg = nil;
				UIImage* aDownBg = nil;
				BOOL aUsedTextures = NO;

				if (self.stoneTexturesLoaded)
				{
					aNormalBg = RenderStoneThreeSliceImage(
						self.stoneLeftNormal,
						self.stoneMiddleNormal,
						self.stoneRightNormal,
						aSize,
						aScale);
					aDownBg = RenderStoneThreeSliceImage(
						self.stoneLeftDown,
						self.stoneMiddleDown,
						self.stoneRightDown,
						aSize,
						aScale);
					aUsedTextures = (aNormalBg != nil && aDownBg != nil);
				}

				if (!aUsedTextures)
				{
					aNormalBg = RenderStoneFallbackImage(aSize, NO, aScale);
					aDownBg = RenderStoneFallbackImage(aSize, YES, aScale);
				}

				if (aNormalBg != nil && aDownBg != nil)
				{
					[self.pillButton setBackgroundImage:aNormalBg forState:UIControlStateNormal];
					[self.pillButton setBackgroundImage:aDownBg forState:UIControlStateHighlighted];
					self.cachedStoneBgSize = aSize;
					self.cachedStoneBgScale = aScale;
					self.usingStoneTextures = aUsedTextures;
				}
			}
		}
	}

	if (self.camQuickButton != nil && self.camBtnShadowView != nil)
	{
		CGSize aCamSize = self.camBtnShadowView.bounds.size;
		if (aCamSize.width >= 4.0 && aCamSize.height >= 4.0)
		{
			BOOL aSizeChanged = (std::fabs(aCamSize.width - self.cachedCamBgSize.width) > 0.25 ||
				std::fabs(aCamSize.height - self.cachedCamBgSize.height) > 0.25);
			BOOL aScaleChanged = (std::fabs(aScale - self.cachedCamBgScale) > 0.05);
			BOOL aTextureStateChanged = (self.usingCamStoneTextures != self.stoneTexturesLoaded);

			if (force || aSizeChanged || aScaleChanged || aTextureStateChanged)
			{
				UIImage* aNormalBg = nil;
				UIImage* aDownBg = nil;
				BOOL aUsedTextures = NO;

				if (self.stoneTexturesLoaded)
				{
					aNormalBg = RenderStoneThreeSliceImage(
						self.stoneLeftNormal,
						self.stoneMiddleNormal,
						self.stoneRightNormal,
						aCamSize,
						aScale);
					aDownBg = RenderStoneThreeSliceImage(
						self.stoneLeftDown,
						self.stoneMiddleDown,
						self.stoneRightDown,
						aCamSize,
						aScale);
					aUsedTextures = (aNormalBg != nil && aDownBg != nil);
				}

				if (!aUsedTextures)
				{
					aNormalBg = RenderStoneFallbackImage(aCamSize, NO, aScale);
					aDownBg = RenderStoneFallbackImage(aCamSize, YES, aScale);
				}

				if (aNormalBg != nil && aDownBg != nil)
				{
					[self.camQuickButton setBackgroundImage:aNormalBg forState:UIControlStateNormal];
					[self.camQuickButton setBackgroundImage:aDownBg forState:UIControlStateHighlighted];
					self.cachedCamBgSize = aCamSize;
					self.cachedCamBgScale = aScale;
					self.usingCamStoneTextures = aUsedTextures;
				}
			}
		}
	}
}

- (void)applyStoneButtonTitlesForActiveCheat:(BOOL)hasActiveCheat
{
	[self.pillButton setAttributedTitle:MakeStoneButtonTitle(@"YXmod", NO, hasActiveCheat)
							   forState:UIControlStateNormal];
	[self.pillButton setAttributedTitle:MakeStoneButtonTitle(@"YXmod", YES, hasActiveCheat)
							   forState:UIControlStateHighlighted];
}

- (void)applyCamQuickButtonStyleForMode:(NSInteger)mode
{
	if (self.camQuickButton == nil || self.camBtnShadowView == nil)
		return;

	NSString* aTitle = (mode == 2) ? @"复位" : ((mode == 1) ? @"视角" : @"视角关");
	[self.camQuickButton setAttributedTitle:MakeStoneQuickButtonTitle(aTitle, NO, mode)
								   forState:UIControlStateNormal];
	[self.camQuickButton setAttributedTitle:MakeStoneQuickButtonTitle(aTitle, YES, mode)
								   forState:UIControlStateHighlighted];
	self.camBtnShadowView.alpha = (mode == 0) ? 0.78f : 1.0f;
}

- (void)buildFloatingPill
{
	self.pillShadowView = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 74, 30)];
	self.pillShadowView.backgroundColor = [UIColor clearColor];
	self.pillShadowView.layer.shadowColor = [UIColor blackColor].CGColor;
	self.pillShadowView.layer.shadowOpacity = 0.24f;
	self.pillShadowView.layer.shadowRadius = 2.0f;
	self.pillShadowView.layer.shadowOffset = CGSizeMake(0, 1);
	[self addSubview:self.pillShadowView];

	self.pillButton = [YXStoneEntryButton buttonWithType:UIButtonTypeCustom];
	self.pillButton.frame = self.pillShadowView.bounds;
	self.pillButton.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	self.pillButton.backgroundColor = [UIColor clearColor];
	self.pillButton.contentHorizontalAlignment = UIControlContentHorizontalAlignmentCenter;
	self.pillButton.contentVerticalAlignment = UIControlContentVerticalAlignmentCenter;
	self.pillButton.baseTitleInsets = UIEdgeInsetsMake(0.0, 6.0, 1.0, 6.0);
	self.pillButton.titleLabel.adjustsFontSizeToFitWidth = YES;
	self.pillButton.titleLabel.minimumScaleFactor = 0.80f;
	self.pillButton.titleLabel.lineBreakMode = NSLineBreakByClipping;
	[self.pillButton addTarget:self action:@selector(onPillTapped) forControlEvents:UIControlEventTouchUpInside];
	[self.pillShadowView addSubview:self.pillButton];

	self.pillStatusDot = [[UIView alloc] initWithFrame:CGRectMake(9, 12, 5, 5)];
	self.pillStatusDot.backgroundColor = [UIColor colorWithRed:0.32 green:0.98 blue:0.42 alpha:1.0];
	self.pillStatusDot.layer.cornerRadius = 2.5f;
	self.pillStatusDot.layer.borderWidth = 0.75f;
	self.pillStatusDot.layer.borderColor = [UIColor colorWithRed:0.04 green:0.14 blue:0.04 alpha:0.92].CGColor;
	self.pillStatusDot.layer.shadowColor = [UIColor colorWithRed:0.32 green:0.98 blue:0.42 alpha:1.0].CGColor;
	self.pillStatusDot.layer.shadowRadius = 2.5f;
	self.pillStatusDot.layer.shadowOpacity = 0.85f;
	self.pillStatusDot.layer.shadowOffset = CGSizeZero;
	self.pillStatusDot.hidden = YES;
	self.pillStatusDot.userInteractionEnabled = NO;
	[self.pillShadowView addSubview:self.pillStatusDot];

	self.pillButton.statusDotView = self.pillStatusDot;
	self.pillButton.baseStatusDotCenter = CGPointMake(11.5, 14.5);

	// Independent PvZ stone quick button left of YXmod (shown only during SCENE_PLAYING when collapsed)
	self.camBtnShadowView = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 56, 30)];
	self.camBtnShadowView.backgroundColor = [UIColor clearColor];
	self.camBtnShadowView.layer.shadowColor = [UIColor blackColor].CGColor;
	self.camBtnShadowView.layer.shadowOpacity = 0.24f;
	self.camBtnShadowView.layer.shadowRadius = 2.0f;
	self.camBtnShadowView.layer.shadowOffset = CGSizeMake(0, 1);
	self.camBtnShadowView.hidden = YES;
	[self addSubview:self.camBtnShadowView];

	self.camQuickButton = [YXStoneEntryButton buttonWithType:UIButtonTypeCustom];
	self.camQuickButton.frame = self.camBtnShadowView.bounds;
	self.camQuickButton.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	self.camQuickButton.backgroundColor = [UIColor clearColor];
	self.camQuickButton.contentHorizontalAlignment = UIControlContentHorizontalAlignmentCenter;
	self.camQuickButton.contentVerticalAlignment = UIControlContentVerticalAlignmentCenter;
	self.camQuickButton.baseTitleInsets = UIEdgeInsetsMake(0.0, 4.0, 1.0, 4.0);
	self.camQuickButton.titleLabel.adjustsFontSizeToFitWidth = YES;
	self.camQuickButton.titleLabel.minimumScaleFactor = 0.78f;
	self.camQuickButton.titleLabel.lineBreakMode = NSLineBreakByClipping;
	[self.camQuickButton addTarget:self action:@selector(onCamQuickButtonTapped) forControlEvents:UIControlEventTouchUpInside];

	UILongPressGestureRecognizer* aCamLongPress = [[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(onCamQuickButtonLongPressed:)];
	aCamLongPress.minimumPressDuration = 0.40;
	aCamLongPress.cancelsTouchesInView = NO;
	[self.camQuickButton addGestureRecognizer:aCamLongPress];
	[self.camBtnShadowView addSubview:self.camQuickButton];

	[self applyStoneButtonTitlesForActiveCheat:NO];
	[self applyCamQuickButtonStyleForMode:1];
	self.lastCamVisualMode = 1;
	self.hasAppliedCamStyle = YES;
	if (![self tryLoadStoneButtonTextures])
	{
		[self scheduleStoneTextureRefreshIfNeeded];
	}
	[self refreshStoneButtonBackgroundIfNeededForce:YES];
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

- (void)updateSandboxZombieSelectionStyles
{
	UIColor* aSelectedTint = [UIColor colorWithRed:0.20 green:0.82 blue:0.46 alpha:1.0];
	for (UIButton* aBtn in self.sandboxZombieButtons)
	{
		BOOL isSelected = (aBtn.tag == self.selectedSandboxZombieIndex);
		if (isSelected)
		{
			aBtn.backgroundColor = [aSelectedTint colorWithAlphaComponent:0.42];
			aBtn.layer.borderColor = [aSelectedTint colorWithAlphaComponent:0.88].CGColor;
			aBtn.layer.borderWidth = 1.0f;
			[aBtn setTitleColor:[UIColor whiteColor] forState:UIControlStateNormal];
			aBtn.titleLabel.font = [UIFont systemFontOfSize:12.5 weight:UIFontWeightBold];
		}
		else
		{
			aBtn.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.09];
			aBtn.layer.borderColor = [UIColor colorWithWhite:1.0 alpha:0.18].CGColor;
			aBtn.layer.borderWidth = 0.65f;
			[aBtn setTitleColor:[UIColor colorWithWhite:1.0 alpha:0.80] forState:UIControlStateNormal];
			aBtn.titleLabel.font = [UIFont systemFontOfSize:12.5 weight:UIFontWeightMedium];
		}
	}
}

- (UIView*)makeSandboxZombiePickerRow
{
	UIView* aRow = [[UIView alloc] init];
	aRow.translatesAutoresizingMaskIntoConstraints = NO;
	[aRow.heightAnchor constraintEqualToConstant:48.0f].active = YES;

	UIScrollView* aScroll = [[UIScrollView alloc] init];
	aScroll.translatesAutoresizingMaskIntoConstraints = NO;
	aScroll.showsHorizontalScrollIndicator = NO;
	aScroll.showsVerticalScrollIndicator = NO;
	aScroll.alwaysBounceHorizontal = YES;
	[aRow addSubview:aScroll];

	UIStackView* aChipStack = [[UIStackView alloc] init];
	aChipStack.translatesAutoresizingMaskIntoConstraints = NO;
	aChipStack.axis = UILayoutConstraintAxisHorizontal;
	aChipStack.spacing = 6.0f;
	aChipStack.alignment = UIStackViewAlignmentCenter;
	[aScroll addSubview:aChipStack];

	NSArray<NSString*>* aNames = @[@"普通", @"路障", @"铁桶", @"铁门", @"橄榄球", @"冰车", @"巨人", @"红眼巨人"];
	NSMutableArray<UIButton*>* aButtons = [NSMutableArray arrayWithCapacity:aNames.count];
	UIFont* aMeasureFont = [UIFont systemFontOfSize:12.5 weight:UIFontWeightBold];

	for (NSUInteger i = 0; i < aNames.count; ++i)
	{
		NSString* aTitle = aNames[i];
		UIButton* aBtn = [UIButton buttonWithType:UIButtonTypeSystem];
		aBtn.translatesAutoresizingMaskIntoConstraints = NO;
		aBtn.tag = static_cast<NSInteger>(i);
		[aBtn setTitle:aTitle forState:UIControlStateNormal];
		aBtn.layer.cornerRadius = 14.0f;
		aBtn.layer.cornerCurve = kCACornerCurveContinuous;
		[aBtn addTarget:self action:@selector(onSandboxZombieChipTapped:) forControlEvents:UIControlEventTouchUpInside];

		CGFloat aTextW = std::ceil([aTitle sizeWithAttributes:@{ NSFontAttributeName: aMeasureFont }].width);
		[aBtn.widthAnchor constraintEqualToConstant:MAX(46.0f, aTextW + 20.0f)].active = YES;
		[aBtn.heightAnchor constraintEqualToConstant:28.0f].active = YES;

		[aChipStack addArrangedSubview:aBtn];
		[aButtons addObject:aBtn];
	}

	self.sandboxZombieButtons = aButtons;
	self.selectedSandboxZombieIndex = 0;
	[self updateSandboxZombieSelectionStyles];

	[NSLayoutConstraint activateConstraints:@[
		[aScroll.topAnchor constraintEqualToAnchor:aRow.topAnchor],
		[aScroll.bottomAnchor constraintEqualToAnchor:aRow.bottomAnchor],
		[aScroll.leadingAnchor constraintEqualToAnchor:aRow.leadingAnchor],
		[aScroll.trailingAnchor constraintEqualToAnchor:aRow.trailingAnchor],

		[aChipStack.leadingAnchor constraintEqualToAnchor:aScroll.contentLayoutGuide.leadingAnchor constant:12.0f],
		[aChipStack.trailingAnchor constraintEqualToAnchor:aScroll.contentLayoutGuide.trailingAnchor constant:-12.0f],
		[aChipStack.topAnchor constraintEqualToAnchor:aScroll.contentLayoutGuide.topAnchor],
		[aChipStack.bottomAnchor constraintEqualToAnchor:aScroll.contentLayoutGuide.bottomAnchor],
		[aChipStack.heightAnchor constraintEqualToAnchor:aScroll.frameLayoutGuide.heightAnchor],
	]];

	return aRow;
}

- (UIView*)makeSandboxRowPickerRow
{
	UIView* aRow = [[UIView alloc] init];
	aRow.translatesAutoresizingMaskIntoConstraints = NO;
	[aRow.heightAnchor constraintEqualToConstant:46.0f].active = YES;

	UILabel* aLabel = [[UILabel alloc] init];
	aLabel.translatesAutoresizingMaskIntoConstraints = NO;
	aLabel.text = @"刷怪行";
	aLabel.textColor = [UIColor colorWithWhite:1.0 alpha:0.94];
	aLabel.font = [UIFont systemFontOfSize:14.5 weight:UIFontWeightMedium];
	[aRow addSubview:aLabel];

	self.sandboxRowSegment = [[UISegmentedControl alloc] initWithItems:@[@"随机", @"1", @"2", @"3", @"4", @"5", @"6"]];
	self.sandboxRowSegment.translatesAutoresizingMaskIntoConstraints = NO;
	self.sandboxRowSegment.selectedSegmentIndex = 0;
	self.sandboxRowSegment.apportionsSegmentWidthsByContent = YES;
	self.sandboxRowSegment.backgroundColor = [UIColor colorWithWhite:1.0 alpha:0.10];
	self.sandboxRowSegment.selectedSegmentTintColor = [UIColor colorWithRed:0.20 green:0.76 blue:0.46 alpha:0.85];
	[self.sandboxRowSegment setTitleTextAttributes:@{
		NSForegroundColorAttributeName: [UIColor colorWithWhite:1.0 alpha:0.78],
		NSFontAttributeName: [UIFont systemFontOfSize:12.5 weight:UIFontWeightMedium]
	} forState:UIControlStateNormal];
	[self.sandboxRowSegment setTitleTextAttributes:@{
		NSForegroundColorAttributeName: [UIColor whiteColor],
		NSFontAttributeName: [UIFont systemFontOfSize:12.5 weight:UIFontWeightBold]
	} forState:UIControlStateSelected];
	[aRow addSubview:self.sandboxRowSegment];

	[NSLayoutConstraint activateConstraints:@[
		[aLabel.leadingAnchor constraintEqualToAnchor:aRow.leadingAnchor constant:14.0f],
		[aLabel.centerYAnchor constraintEqualToAnchor:aRow.centerYAnchor],
		[self.sandboxRowSegment.leadingAnchor constraintGreaterThanOrEqualToAnchor:aLabel.trailingAnchor constant:10.0f],
		[self.sandboxRowSegment.trailingAnchor constraintEqualToAnchor:aRow.trailingAnchor constant:-12.0f],
		[self.sandboxRowSegment.centerYAnchor constraintEqualToAnchor:aRow.centerYAnchor],
		[self.sandboxRowSegment.widthAnchor constraintEqualToConstant:244.0f],
		[self.sandboxRowSegment.heightAnchor constraintEqualToConstant:28.0f],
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

	// 4. 测试沙盒
	UIView* aSandboxZombieRow = [self makeSandboxZombiePickerRow];
	UIView* aSandboxRowPicker = [self makeSandboxRowPickerRow];
	self.sandboxSpawnOneButton = [self makeCapsuleButtonWithTitle:@"刷 1 只"
															 tint:[UIColor colorWithRed:0.22 green:0.84 blue:0.48 alpha:1.0]
														   action:@selector(onSandboxSpawnOneTapped)];
	self.sandboxSpawnAllRowsButton = [self makeCapsuleButtonWithTitle:@"全行各刷 1 只"
																 tint:[UIColor colorWithRed:0.24 green:0.76 blue:0.98 alpha:1.0]
															   action:@selector(onSandboxSpawnAllRowsTapped)];
	self.sandboxClearZombiesButton = [self makeCapsuleButtonWithTitle:@"清空僵尸"
																 tint:[UIColor colorWithRed:0.96 green:0.34 blue:0.34 alpha:1.0]
															   action:@selector(onSandboxClearZombiesTapped)];
	UIView* aPauseSpawningRow = [self makeSwitchRowWithTitle:@"暂停自然出怪"
													  action:@selector(onPauseNaturalSpawningChanged:)
												   outSwitch:&_pauseNaturalSpawningSwitch];
	[self.contentStack addArrangedSubview:[self makeSectionCardWithTitle:@"测试沙盒"
																	rows:@[
																		aSandboxZombieRow,
																		aSandboxRowPicker,
																		[self makeActionRowWithButtons:@[
																			self.sandboxSpawnOneButton,
																			self.sandboxSpawnAllRowsButton,
																			self.sandboxClearZombiesButton
																		]],
																		aPauseSpawningRow
																	]]];

	// 5. 系统与显示
	UIView* aHapticsRow = [self makeSwitchRowWithTitle:@"触感震动" action:@selector(onHapticsChanged:) outSwitch:&_hapticsSwitch];
	UIView* aSharpenRow = [self makeSwitchRowWithTitle:@"画面锐化" action:@selector(onSharpenChanged:) outSwitch:&_sharpenSwitch];
	UIView* aZombieHealthBarsRow = [self makeSwitchRowWithTitle:@"僵尸血条" action:@selector(onZombieHealthBarsChanged:) outSwitch:&_zombieHealthBarsSwitch];
	UIView* aDamageNumbersRow = [self makeSwitchRowWithTitle:@"伤害飘字" action:@selector(onDamageNumbersChanged:) outSwitch:&_damageNumbersSwitch];
	UIView* aFreeCameraRow = [self makeSwitchRowWithTitle:@"自由视角缩放 (1x~4x)" action:@selector(onFreeCameraChanged:) outSwitch:&_freeCameraSwitch];
	UIView* aUnlockAllRow = [self makeSwitchRowWithTitle:@"解锁全部模式" action:@selector(onUnlockAllChanged:) outSwitch:&_unlockAllSwitch];
	self.unlockAllSaveButton = [self makeCapsuleButtonWithTitle:@"一键全解锁存档"
														   tint:[UIColor colorWithRed:0.98 green:0.72 blue:0.18 alpha:1.0]
														 action:@selector(onUnlockAllSaveTapped)];
	[self.contentStack addArrangedSubview:[self makeSectionCardWithTitle:@"系统与显示"
																	rows:@[
																		aHapticsRow,
																		aSharpenRow,
																		aZombieHealthBarsRow,
																		aDamageNumbersRow,
																		aFreeCameraRow,
																		aUnlockAllRow,
																		[self makeActionRowWithButtons:@[self.unlockAllSaveButton]]
																	]]];
}

#pragma mark - Layout

- (void)layoutSubviews
{
	[super layoutSubviews];

	self.backdropView.frame = self.bounds;
	[self refreshStoneButtonBackgroundIfNeededForce:NO];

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
	if (!self.stoneTexturesLoaded && [self tryLoadStoneButtonTextures])
	{
		[self refreshStoneButtonBackgroundIfNeededForce:YES];
	}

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

	// Position the YXmod stone button immediately to the left of the in-game top-right Menu button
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
			self.pillButton.baseStatusDotCenter = CGPointMake(11.5, aTargetFrame.size.height * 0.5 - 0.5);
		}

		// Position the free-camera stone quick button 6pt to the left of YXmod with identical height & Y
		const CGFloat aCamW = 56.0f;
		const CGFloat aCamH = aTargetFrame.size.height;
		const CGFloat aCamX = MAX(aSafe.left + 8.0, aTargetFrame.origin.x - aCamW - 6.0);
		const CGFloat aCamY = aTargetFrame.origin.y;
		CGRect aCamTargetFrame = CGRectMake(std::round(aCamX), std::round(aCamY), std::round(aCamW), std::round(aCamH));
		if (self.camBtnShadowView != nil &&
			(!self.hasCachedCamLayout ||
			 std::fabs(aCamTargetFrame.origin.x - self.cachedCamFrame.origin.x) > 0.5 ||
			 std::fabs(aCamTargetFrame.origin.y - self.cachedCamFrame.origin.y) > 0.5 ||
			 std::fabs(aCamTargetFrame.size.width - self.cachedCamFrame.size.width) > 0.5 ||
			 std::fabs(aCamTargetFrame.size.height - self.cachedCamFrame.size.height) > 0.5))
		{
			self.cachedCamFrame = aCamTargetFrame;
			self.hasCachedCamLayout = YES;
			self.camBtnShadowView.frame = aCamTargetFrame;
		}
	}

	[self refreshStoneButtonBackgroundIfNeededForce:NO];

	self.lastShowCamButton = state.mShowFreeCameraButton ? YES : NO;
	if (self.camBtnShadowView != nil)
	{
		BOOL aShouldShowCam = (state.mShowFreeCameraButton && !self.expanded);
		if (self.camBtnShadowView.hidden == aShouldShowCam)
		{
			self.camBtnShadowView.hidden = !aShouldShowCam;
		}
	}

	NSInteger aCamMode = !state.mEnableFreeCamera ? 0 : (state.mIsCameraZoomed ? 2 : 1);
	if (!self.hasAppliedCamStyle || self.lastCamVisualMode != aCamMode)
	{
		self.hasAppliedCamStyle = YES;
		self.lastCamVisualMode = aCamMode;
		[self applyCamQuickButtonStyleForMode:aCamMode];
	}

	if (!self.hasAppliedActiveStyle || self.lastActiveCheat != state.mHasActiveCheat)
	{
		self.hasAppliedActiveStyle = YES;
		self.lastActiveCheat = state.mHasActiveCheat;
		self.pillStatusDot.hidden = !state.mHasActiveCheat;
		self.pillButton.baseTitleInsets = state.mHasActiveCheat
			? UIEdgeInsetsMake(0.0, 16.0, 1.0, 5.0)
			: UIEdgeInsetsMake(0.0, 6.0, 1.0, 6.0);
		[self applyStoneButtonTitlesForActiveCheat:(state.mHasActiveCheat ? YES : NO)];
	}

	// Sync control values only when changed so user interactions stay smooth
	if (self.autoCollectSwitch.isOn != state.mAutoCollect) [self.autoCollectSwitch setOn:state.mAutoCollect animated:NO];
	if (self.noCooldownSwitch.isOn != state.mNoCooldown) [self.noCooldownSwitch setOn:state.mNoCooldown animated:NO];
	if (self.invincibleSwitch.isOn != state.mInvinciblePlants) [self.invincibleSwitch setOn:state.mInvinciblePlants animated:NO];
	if (self.freePlantSwitch.isOn != state.mFreeOverlapPlanting) [self.freePlantSwitch setOn:state.mFreeOverlapPlanting animated:NO];
	if (self.fastAttackSwitch.isOn != state.mFastAttack) [self.fastAttackSwitch setOn:state.mFastAttack animated:NO];
	if (self.freezeZombiesSwitch.isOn != state.mFreezeZombies) [self.freezeZombiesSwitch setOn:state.mFreezeZombies animated:NO];
	if (self.pauseNaturalSpawningSwitch.isOn != state.mPauseNaturalSpawning) [self.pauseNaturalSpawningSwitch setOn:state.mPauseNaturalSpawning animated:NO];
	if (self.hapticsSwitch.isOn != state.mHaptics) [self.hapticsSwitch setOn:state.mHaptics animated:NO];
	if (self.sharpenSwitch.isOn != state.mSharpen) [self.sharpenSwitch setOn:state.mSharpen animated:NO];
	if (self.zombieHealthBarsSwitch.isOn != state.mShowZombieHealthBars) [self.zombieHealthBarsSwitch setOn:state.mShowZombieHealthBars animated:NO];
	if (self.damageNumbersSwitch.isOn != state.mShowDamageNumbers) [self.damageNumbersSwitch setOn:state.mShowDamageNumbers animated:NO];
	if (self.freeCameraSwitch.isOn != state.mEnableFreeCamera) [self.freeCameraSwitch setOn:state.mEnableFreeCamera animated:NO];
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
		self.sandboxSpawnOneButton.enabled = state.mCanUseBattleActions;
		self.sandboxSpawnAllRowsButton.enabled = state.mCanUseBattleActions;
		self.sandboxClearZombiesButton.enabled = state.mCanUseBattleActions;
		CGFloat aAlpha = state.mCanUseBattleActions ? 1.0f : 0.45f;
		self.addSunButton.alpha = aAlpha;
		self.killAllButton.alpha = aAlpha;
		self.restoreMowersButton.alpha = aAlpha;
		self.instantWinButton.alpha = aAlpha;
		self.sandboxSpawnOneButton.alpha = aAlpha;
		self.sandboxSpawnAllRowsButton.alpha = aAlpha;
		self.sandboxClearZombiesButton.alpha = aAlpha;
	}
}

- (void)setExpandedState:(BOOL)expanded animated:(BOOL)animated notify:(BOOL)notify
{
	if (self.expanded == expanded)
		return;

	self.expanded = expanded;
	if (self.camBtnShadowView != nil)
	{
		self.camBtnShadowView.hidden = (expanded || !self.lastShowCamButton);
	}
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

- (void)onZombieHealthBarsChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_SHOW_ZOMBIE_HEALTH_BARS intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onDamageNumbersChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_SHOW_DAMAGE_NUMBERS intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onFreeCameraChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_ENABLE_FREE_CAMERA intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onCamQuickButtonTapped
{
	if (self.camLongPressConsumed)
	{
		self.camLongPressConsumed = NO;
		return;
	}

	if (self.lastCamVisualMode == 2)
	{
		[self dispatchAction:IOSModMenu::ActionId::RESET_FREE_CAMERA intVal:1 floatVal:0.0f];
	}
	else if (self.lastCamVisualMode == 1)
	{
		[self dispatchAction:IOSModMenu::ActionId::SET_ENABLE_FREE_CAMERA intVal:0 floatVal:0.0f];
	}
	else
	{
		[self dispatchAction:IOSModMenu::ActionId::SET_ENABLE_FREE_CAMERA intVal:1 floatVal:0.0f];
	}
}

- (void)onCamQuickButtonLongPressed:(UILongPressGestureRecognizer*)recognizer
{
	if (recognizer.state == UIGestureRecognizerStateBegan)
	{
		if (self.lastCamVisualMode == 2)
		{
			self.camLongPressConsumed = YES;
			self.camQuickButton.highlighted = NO;
			[self dispatchAction:IOSModMenu::ActionId::RESET_AND_DISABLE_FREE_CAMERA intVal:1 floatVal:0.0f];
		}
	}
	else if (recognizer.state == UIGestureRecognizerStateEnded ||
			 recognizer.state == UIGestureRecognizerStateCancelled ||
			 recognizer.state == UIGestureRecognizerStateFailed)
	{
		__weak YXModOverlayView* aWeakSelf = self;
		dispatch_async(dispatch_get_main_queue(), ^{
			YXModOverlayView* aStrongSelf = aWeakSelf;
			if (aStrongSelf != nil)
			{
				aStrongSelf.camLongPressConsumed = NO;
			}
		});
	}
}

- (void)onUnlockAllChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_UNLOCK_ALL intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
}

- (void)onUnlockAllSaveTapped
{
	[self dispatchAction:IOSModMenu::ActionId::UNLOCK_ALL_SAVE intVal:1 floatVal:0.0f];

	if (self.unlockAllSaveButton != nil)
	{
		UIColor* aDoneTint = [UIColor colorWithRed:0.24 green:0.86 blue:0.48 alpha:1.0];
		[self.unlockAllSaveButton setTitle:@"✓ 已全解锁并保存" forState:UIControlStateNormal];
		self.unlockAllSaveButton.backgroundColor = [aDoneTint colorWithAlphaComponent:0.32];
		self.unlockAllSaveButton.layer.borderColor = [aDoneTint colorWithAlphaComponent:0.65].CGColor;

		__weak YXModOverlayView* aWeakSelf = self;
		dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.8 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
			YXModOverlayView* aStrongSelf = aWeakSelf;
			if (aStrongSelf == nil || aStrongSelf.unlockAllSaveButton == nil)
				return;
			UIColor* aBaseTint = [UIColor colorWithRed:0.98 green:0.72 blue:0.18 alpha:1.0];
			[aStrongSelf.unlockAllSaveButton setTitle:@"一键全解锁存档" forState:UIControlStateNormal];
			aStrongSelf.unlockAllSaveButton.backgroundColor = [aBaseTint colorWithAlphaComponent:0.26];
			aStrongSelf.unlockAllSaveButton.layer.borderColor = [aBaseTint colorWithAlphaComponent:0.55].CGColor;
		});
	}
}

- (void)onSandboxZombieChipTapped:(UIButton*)sender
{
	self.selectedSandboxZombieIndex = sender.tag;
	[self updateSandboxZombieSelectionStyles];
}

- (void)onSandboxSpawnOneTapped
{
	NSInteger aSeg = self.sandboxRowSegment ? self.sandboxRowSegment.selectedSegmentIndex : 0;
	int aRow = (aSeg <= 0) ? -1 : static_cast<int>(aSeg - 1);
	[self dispatchAction:IOSModMenu::ActionId::SANDBOX_SPAWN_ONE
				  intVal:static_cast<int>(self.selectedSandboxZombieIndex)
				floatVal:static_cast<float>(aRow)];
}

- (void)onSandboxSpawnAllRowsTapped
{
	[self dispatchAction:IOSModMenu::ActionId::SANDBOX_SPAWN_ALL_ROWS
				  intVal:static_cast<int>(self.selectedSandboxZombieIndex)
				floatVal:-1.0f];
}

- (void)onSandboxClearZombiesTapped
{
	[self dispatchAction:IOSModMenu::ActionId::SANDBOX_CLEAR_ZOMBIES intVal:1 floatVal:0.0f];
}

- (void)onPauseNaturalSpawningChanged:(UISwitch*)sender
{
	[self dispatchAction:IOSModMenu::ActionId::SET_PAUSE_NATURAL_SPAWNING intVal:(sender.isOn ? 1 : 0) floatVal:0.0f];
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
			[gOverlayView invalidateTextureRefreshTimer];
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
