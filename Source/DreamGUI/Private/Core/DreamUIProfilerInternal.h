// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include <atomic>

class UDreamCanvas;
class UDreamWidget;
class UDreamUIManagerWorldSubsystem;

namespace DreamUIProfile
{
	enum class EReason : uint8 { Measure, Arrange, Refresh, Rebatch, Transform, Hierarchy };

	// A single relaxed load on the inactive path. Never touch the session on a worker.
	FORCEINLINE bool Active()
	{
#if UE_BUILD_SHIPPING
		return false;
#else
		extern std::atomic_bool Recording;
		return Recording.load(std::memory_order_relaxed) && IsInGameThread();
#endif
	}

	struct FClock
	{
		const uint64 Start = Active() ? FPlatformTime::Cycles64() : 0;
		FORCEINLINE double ElapsedMs() const
		{
			return Start ? FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Start) : 0.0;
		}
	};

	void Tick(UDreamUIManagerWorldSubsystem* Manager, float DeltaTime, double TickMs, double LayoutMs, double CanvasMs, int32 LayoutPasses);
	void Submit(UDreamUIManagerWorldSubsystem* Manager, double SubmitMs);
	void Dirty(UDreamWidget* Widget, EReason Reason);
	void Hit(UDreamWidget* Widget, double Distance, const FVector& Location);
	void TargetRequested(UDreamCanvas* Canvas);
	void Timed(UDreamCanvas* Canvas, double Ms);
	void Timed(UDreamWidget* Widget, double Ms, bool bLayout);

	struct FWidgetScope
	{
		UDreamWidget* Widget;
		bool bLayout;
		FClock Clock;
		FORCEINLINE FWidgetScope(UDreamWidget* InWidget, bool bInLayout) : Widget(InWidget), bLayout(bInLayout) {}
		FORCEINLINE ~FWidgetScope()
		{
			if (Clock.Start) Timed(Widget, Clock.ElapsedMs(), bLayout);
		}
	};

	struct FCanvasScope
	{
		UDreamCanvas* Canvas;
		FClock Clock;
		explicit FORCEINLINE FCanvasScope(UDreamCanvas* InCanvas) : Canvas(InCanvas) {}
		FORCEINLINE ~FCanvasScope()
		{
			if (Clock.Start) Timed(Canvas, Clock.ElapsedMs());
		}
	};
}
