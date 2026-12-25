// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** Uniforms for a group of rectangles. Identical clock samples drive vertex placement and CPU hit testing. */
struct FDreamUIRectAnimationFrame
{
	/** xy = phase offset and drift, zw = the same at the pose time (which may be frozen). */
	FVector4f Phase = FVector4f(0, 0, 0, 0);
	/** Weights for the authored angle, initial phase, cosine and a common angular offset, in degrees. */
	FVector4f Angle = FVector4f(1, 0, 0, 0);
	/** xy = scale base and crest gain, zw = palette position base and squared crest gain. */
	FVector4f Wave = FVector4f(1, 0, 0, 0);
	/** xy = palette bias gain and last palette index. */
	FVector2f PaletteRange = FVector2f::ZeroVector;
	/** Centre, radius and half-width of an optional radial highlight. */
	FVector4f Pulse = FVector4f(0, 0, 0, 0);
	uint32 PulseColor = 0;
	/** Nonzero ids identify the few hovered or pressed instances, without touching the vertex stream. */
	FUintVector4 OverrideIds = FUintVector4(0, 0, 0, 0);
	FUintVector4 OverrideColors = FUintVector4(0, 0, 0, 0);
	/** Packed sRGB RGBA bytes, 4 per constant register. */
	FUintVector4 Palette[64] = {};
};

/** Written and read only on the render thread. Pass recording retains an immutable snapshot. */
struct FDreamUIRectAnimationState
{
	TSharedPtr<const FDreamUIRectAnimationFrame, ESPMode::ThreadSafe> Current;
};

/** The part of an animated rectangle that stays constant across frames. */
struct FDreamUIRectAnimationBinding
{
	TSharedPtr<FDreamUIRectAnimationState, ESPMode::ThreadSafe> State;
	FVector4f Motion = FVector4f(0, 0, 0, 0); // phase, bias, angle, nonzero instance id
	FVector2f Position = FVector2f::ZeroVector;
};
