// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamUIRender/DreamUIRectAnimation.h"

/**
 * One affine rectangle in the same space as its four mesh vertices. Corner (0,0) is the bottom left in local space.
 * The UV boxes hold corners 0 and 3, including soft edges and the sprite's actual subrectangle in the atlas.
 * MainRectVS reads these attributes once per hardware instance.
 */
struct FDreamUIRectInstance
{
	FVector4f OriginAndRow;     // xyz position of corner 0, w rect shape row
	FVector4f AxisUAndWidget;   // xyz from 0 to 1, w widget record
	FVector4f AxisVAndLayer;    // xyz from 0 to 2, w render layer row (zero on a cross-canvas run)
	FVector4f RectUV;
	FVector4f SpriteUV;
	FVector4f Motion = FVector4f(0, 0, 0, 0);
	FVector2f Position = FVector2f::ZeroVector;
	FColor Color;
};

/** A section snapshot survives a pool, patch or release of the originating canvas while its pass is being recorded. */
struct FDreamUIRectInstanceSection
{
	TArray<FDreamUIRectInstance, TInlineAllocator<1>> Instances;
	/** No layer or clip references private to this canvas. The renderer must still check the view and draw state. */
	bool bCanMerge = true;
	TSharedPtr<FDreamUIRectAnimationState, ESPMode::ThreadSafe> Animation;
};

using FDreamUIRectInstanceSectionPtr = TSharedPtr<const FDreamUIRectInstanceSection, ESPMode::ThreadSafe>;
