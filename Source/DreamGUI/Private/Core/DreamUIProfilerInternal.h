// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "HAL/PlatformTime.h"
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

	// Workers only read this flag. They never inspect the world or resolve weak objects.
	FORCEINLINE bool RecordingOnAnyThread()
	{
#if UE_BUILD_SHIPPING
		return false;
#else
		extern std::atomic_bool Recording;
		return Recording.load(std::memory_order_relaxed);
#endif
	}

	bool Captures(const UObject* Object);

	// Stack on the game thread only. A nested setter restores its caller, including across callbacks.
	struct FPropertyScope
	{
		const TCHAR* Property;
		FPropertyScope* Previous = nullptr;
		FORCEINLINE explicit FPropertyScope(const TCHAR* InName) : Property(Active() ? InName : nullptr)
		{
			if (Property)
			{
				Previous = Current;
				Current = this;
			}
		}
		FORCEINLINE ~FPropertyScope() { if (Property) Current = Previous; }
		static FPropertyScope* Current;
	};

	void Poll(UObject* Target, const FString& Source, double Ms);

	// Resolve the recording world at the manager or canvas boundary, outside per-widget loops.
	struct FClock
	{
		const uint64 Start;
		explicit FORCEINLINE FClock(bool bMeasure) : Start(bMeasure ? FPlatformTime::Cycles64() : 0) {}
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
		FORCEINLINE FWidgetScope(UDreamWidget* InWidget, bool bInLayout, bool bMeasure)
			: Widget(InWidget), bLayout(bInLayout), Clock(bMeasure) {}
		FORCEINLINE ~FWidgetScope()
		{
			if (Clock.Start) Timed(Widget, Clock.ElapsedMs(), bLayout);
		}
	};

	struct FCanvasScope
	{
		UDreamCanvas* Canvas;
		FClock Clock;
		FORCEINLINE FCanvasScope(UDreamCanvas* InCanvas, bool bMeasure) : Canvas(InCanvas), Clock(bMeasure) {}
		FORCEINLINE ~FCanvasScope()
		{
			if (Clock.Start) Timed(Canvas, Clock.ElapsedMs());
		}
	};
}
