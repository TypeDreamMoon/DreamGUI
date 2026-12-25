// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamRectBlock;
struct FDreamRectAnimationData;

/** Per-instance constants. Phase in radians, Angle in degrees, Position in the pulse's coordinate system. */
struct FDreamRectAnimationItem
{
	float Phase = 0.f;
	float Bias = .5f;
	float Angle = 0.f;
	FVector2f Position = FVector2f::ZeroVector;
};

/**
 * Phase(t) = Phase + PhaseRate*t + DriftAmplitude*sin(DriftRate*t)*(2*Bias-1).
 * Crest = (1+sin(Phase(t)))/2. Angle and scale use the pose clock, palette lookup uses the live clock.
 */
struct FDreamRectAnimationParameters
{
	float PhaseRate = 0.f;
	float DriftAmplitude = 0.f;
	float DriftRate = 0.f;
	/** AngleWeight*Angle + AnglePhase*Phase + AngleCosine*cos(Phase(t)) + AngleRate*t, in degrees. */
	float AngleWeight = 1.f;
	float AnglePhase = 0.f;
	float AngleCosine = 0.f;
	float AngleRate = 0.f;
	/** ScaleBase + ScaleCrest*Crest. Keep both endpoints in (0,1] for conservative bounds. */
	float ScaleBase = 1.f;
	float ScaleCrest = 0.f;
	/** Clamped palette coordinate, ValueBase + ValueCrestSquared*Crest*Crest + ValueBias*Bias. */
	float ValueBase = 0.f;
	float ValueCrestSquared = 1.f;
	float ValueBias = 0.f;
	TOptional<float> FrozenPoseTime;
};

struct FDreamRectPulse
{
	FVector2f Center = FVector2f::ZeroVector;
	float Radius = 0.f;
	float HalfWidth = 0.f;
	FColor Color = FColor::White;
};

struct FDreamRectPose
{
	float Angle = 0.f;
	float Scale = 1.f;
	FColor Color = FColor::White;
};

/**
 * Game-thread group of registered rect blocks sharing a clock and a palette. SetUseRectInstancing(true)
 * before Bind to opt into vertex animation. Other blocks use ordinary transform and colour setters.
 * Binding owns the render roll, scale and visual colour until Unbind or Reset, which restore them.
 * Vertex animation leaves the authored transform alone. Read Sample for the displayed values.
 */
class DREAMGUI_API FDreamRectAnimation final
{
public:
	FDreamRectAnimation();
	~FDreamRectAnimation();
	FDreamRectAnimation(const FDreamRectAnimation&) = delete;
	FDreamRectAnimation& operator=(const FDreamRectAnimation&) = delete;

	/** 1 to 256 sRGB entries, sampled with floor(saturate(value)*(count-1)). Default is white. */
	bool SetPalette(TConstArrayView<FColor> InPalette);
	bool SetParameters(const FDreamRectAnimationParameters& InParameters);
	bool Bind(UDreamRectBlock* InFace, const FDreamRectAnimationItem& InItem);
	void Unbind(UDreamRectBlock* InFace);
	void Reset();

	/** Absolute seconds. Pause by holding this clock, independently of the pulse and colour overrides. */
	void SetFrame(float InTime, const FDreamRectPulse& InPulse = {});
	/** Up to four simultaneous overrides. Empty clears the override and reveals the current colour. */
	bool SetOverride(UDreamRectBlock* InFace, TOptional<FColor> InColor);
	bool Sample(const UDreamRectBlock* InFace, FDreamRectPose& OutPose) const;
	int32 GetGpuCount() const;
	int32 GetCpuCount() const;

private:
	TSharedRef<FDreamRectAnimationData> Data;
};
