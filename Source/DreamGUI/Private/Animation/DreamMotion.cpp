// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Animation/DreamMotion.h"

#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIRuntimeObject.h"
#include "DreamTweenManager.h"
#include "DreamUIWidgetGeometryLibrary.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/GarbageCollection.h"

namespace DreamMotionLocal
{
	// Game thread only. No per-widget allocation, including for rows in lists that do not animate.
	TArray<TWeakObjectPtr<UDreamMotion>> Live;

	bool Under(UDreamWidget* Widget, UDreamWidget* Parent)
	{
		for (; IsValid(Widget); Widget = Widget->GetParent())
		{
			if (Widget == Parent) return true;
		}
		return false;
	}

	bool ValidTime(float Duration, float Delay)
	{
		return FMath::IsFinite(Duration) && Duration > 0 && FMath::IsFinite(Delay) && Delay >= 0;
	}

	struct FRect
	{
		FVector2D Center = FVector2D::ZeroVector;
		FVector2D Size = FVector2D::ZeroVector;

		bool Valid() const
		{
			return !Center.ContainsNaN() && !Size.ContainsNaN() && Size.X > UE_SMALL_NUMBER && Size.Y > UE_SMALL_NUMBER;
		}

		FRect Towards(const FRect& Goal, double Alpha) const
		{
			return {FMath::Lerp(Center, Goal.Center, Alpha), FMath::Lerp(Size, Goal.Size, Alpha)};
		}
	};

	struct FPose
	{
		TWeakObjectPtr<UDreamWidget> Widget;
		FVector2D Offset = FVector2D::ZeroVector;
		FVector Scale = FVector::OneVector;
		float Opacity = 1;
		EDreamWidgetVisibility Visibility = EDreamWidgetVisibility::Visible;

		void Read(UDreamWidget* In)
		{
			Widget = In;
			Offset = In->GetRenderOffset();
			Scale = In->GetRenderScale();
			Opacity = In->GetRenderOpacity();
			Visibility = In->GetVisibility();
		}

		void RestoreVisibility() const
		{
			if (Widget.IsValid()) Widget->SetRenderOpacity(Opacity);
			if (Widget.IsValid()) Widget->SetVisibility(Visibility);
		}
	};

	// Positions and edge lengths are measured in the parent's plane. As in GetRenderLocalTransform, compose the
	// render transform with the layout's scale and rotation. No FLIP operation writes an anchor, pivot or slot.
	FTransform Compose(const UDreamWidget& Widget, FVector2D Offset, FVector Scale)
	{
		const FVector2D P = Widget.GetLocalSpaceLeftBottomPoint() + Widget.GetSize() * Widget.GetRenderTransformPivot();
		const FVector Pivot(0, P.X, P.Y);
		const FVector Translation(Widget.GetRenderTranslation().X, Offset.X, Offset.Y);
		const FTransform RotationScale(Widget.GetRenderRotation().Quaternion(), FVector::ZeroVector, Scale);
		return FTransform(-Pivot) * RotationScale * FTransform(Pivot + Translation) * Widget.GetLocalTransform();
	}

	FRect Measure(const UDreamWidget& Widget, const FTransform& Transform)
	{
		const FVector2D C = Widget.GetLocalSpaceLeftBottomPoint() + Widget.GetSize() * 0.5;
		const FVector Location = Transform.TransformPosition(FVector(0, C.X, C.Y));
		const FVector S = Transform.GetScale3D().GetAbs();
		return {{Location.Y, Location.Z}, Widget.GetSize() * FVector2D(S.Y, S.Z)};
	}

	bool Invert(const FPose& Base, const FRect& Desired, FVector2D& OutOffset, FVector& OutScale)
	{
		const UDreamWidget& Widget = *Base.Widget.Get();
		const FRect Goal = Measure(Widget, Compose(Widget, Base.Offset, Base.Scale));
		if (!Goal.Valid() || !Desired.Valid()) return false;
		const FVector2D Ratio = Desired.Size / Goal.Size;
		OutScale = Base.Scale * FVector(1, Ratio.X, Ratio.Y);
		const FVector2D Shift = Desired.Center - Measure(Widget, Compose(Widget, Base.Offset, OutScale)).Center;
		const FVector Local = Widget.GetLocalTransform().InverseTransformVector(FVector(0, Shift.X, Shift.Y));
		OutOffset = Base.Offset + FVector2D(Local.Y, Local.Z);
		return !OutOffset.ContainsNaN() && !OutScale.ContainsNaN();
	}

	bool Project(UDreamWidget* Widget, APlayerController* Player, FRect& Out)
	{
		FVector2D Min, Max;
		if (!UDreamMotion::ProjectBounds(Widget, Min, Max, Player)) return false;
		Out = {(Min + Max) * 0.5, Max - Min};
		return true;
	}

	bool ToParent(UDreamWidget* Proxy, const FRect& Pixels, FRect& Out)
	{
		UDreamWidget* Parent = Proxy->GetParent();
		if (!IsValid(Parent) || !IsValid(Proxy->GetRootCanvas()) || !Proxy->GetRootCanvas()->IsRenderToScreenSpace()) return false;
		FDreamUIWidgetGeometry Geometry;
		Geometry.Widget = Parent;
		Geometry.LocalSize = Parent->GetSize();
		FVector2D A, B;
		if (!UDreamUIWidgetGeometryLibrary::AbsoluteToLocal(Geometry, Pixels.Center - Pixels.Size * 0.5, A)
			|| !UDreamUIWidgetGeometryLibrary::AbsoluteToLocal(Geometry, Pixels.Center + Pixels.Size * 0.5, B)) return false;
		Out = {Parent->GetLocalSpaceLeftBottomPoint() + (A + B) * 0.5, (B - A).GetAbs()};
		return Out.Valid();
	}

	enum class ETrack : uint8 { Layout, Entry, Spring, Flight, Mask, Scalar, Vector };

	struct FTrack
	{
		ETrack Kind;
		FPose Base, From, To;
		TWeakObjectPtr<UDreamWidget> Parent;
		float Duration = 0;
		float Elapsed = 0;
		bool bDone = false;
		FRect Start, Goal, Displayed;
		FVector2D Displacement = FVector2D::ZeroVector;
		FDreamSpringState Axes[2];
		FDreamSpringParams Params;
		TWeakObjectPtr<APlayerController> Player;
		FDreamClipMask Mask;
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		FName Parameter;
		FLinearColor Initial = FLinearColor::Black;
		FLinearColor Target = FLinearColor::Black;

		FTrack(ETrack InKind, UDreamWidget* Widget, float Seconds = 0, float Delay = 0)
			: Kind(InKind), Parent(Widget->GetParent()), Duration(Seconds), Elapsed(-Delay)
		{
			Base.Read(Widget);
		}

		bool Uses(UDreamWidget* Widget) const
		{
			return Base.Widget == Widget || From.Widget == Widget || To.Widget == Widget;
		}

		bool InSubtree(UDreamWidget* Root) const
		{
			return Under(Base.Widget.Get(), Root) || Under(From.Widget.Get(), Root) || Under(To.Widget.Get(), Root);
		}

		bool Moves() const
		{
			return Kind == ETrack::Layout || Kind == ETrack::Spring || Kind == ETrack::Entry || Kind == ETrack::Flight;
		}

		void WriteParameter(FLinearColor Value) const
		{
			if (!Material.IsValid()) return;
			if (Kind == ETrack::Scalar) Material->SetScalarParameterValue(Parameter, Value.R);
			else Material->SetVectorParameterValue(Parameter, Value);
		}

		void Restore(UDreamMotion* Owner, bool bComplete) const
		{
			if (Kind == ETrack::Scalar || Kind == ETrack::Vector)
			{
				if (!bComplete) WriteParameter(Initial);
				return;
			}
			if (Kind == ETrack::Mask)
			{
				if (Base.Widget.IsValid() && &Base.Widget->GetEffectiveClipMask() == &Mask)
					Base.Widget->SetDrivenClipMask(Owner, nullptr);
				return;
			}
			if (Kind == ETrack::Flight)
			{
				From.RestoreVisibility();
				To.RestoreVisibility();
				Base.RestoreVisibility();
			}
			if (Kind == ETrack::Entry && Base.Widget.IsValid()) Base.Widget->SetRenderOpacity(Base.Opacity);
			if (Kind == ETrack::Spring && bComplete) return;
			if (Base.Widget.IsValid()) Base.Widget->SetRenderOffset(Base.Offset);
			if ((Kind == ETrack::Flight || Kind == ETrack::Layout) && Base.Widget.IsValid()) Base.Widget->SetRenderScale(Base.Scale);
		}

		bool Place(const FRect& Rect)
		{
			FVector2D Offset;
			FVector Scale;
			if (!Base.Widget.IsValid() || !Invert(Base, Rect, Offset, Scale)) return false;
			Base.Widget->SetRenderScale(Scale);
			if (bDone || !Base.Widget.IsValid()) return false;
			Base.Widget->SetRenderOffset(Offset);
			return !bDone && Base.Widget.IsValid();
		}

		bool Sample(float Dt, bool& bComplete);
	};

	struct FMotionKey
	{
		FGuid Guid;
		FName Item;
		TWeakObjectPtr<UObject> Model;

		static FMotionKey Child(UDreamWidget* Widget)
		{
			const FGuid Id = Widget->GetWidgetGuid();
			// An unregistered widget made directly with NewObject may have no authored GUID.
			return {Id, NAME_None, Id.IsValid() ? nullptr : Widget};
		}

		friend bool operator==(const FMotionKey& A, const FMotionKey& B)
		{
			return A.Guid == B.Guid && A.Item == B.Item && A.Model.HasSameIndexAndSerialNumber(B.Model);
		}
		friend uint32 GetTypeHash(const FMotionKey& Key)
		{
			return HashCombineFast(HashCombineFast(GetTypeHash(Key.Guid), GetTypeHash(Key.Item)), GetTypeHash(Key.Model));
		}
	};

	struct FCapture
	{
		FRect Rect;
		TWeakObjectPtr<UDreamWidget> Parent;
		TWeakObjectPtr<UDreamWidget> Row;
		bool bAutomatic = false;
	};
}

bool DreamMotionLocal::FTrack::Sample(float Dt, bool& bComplete)
{
	UDreamWidget* Widget = Base.Widget.Get();
	if (!Widget || bDone) return false;
	if (Kind == ETrack::Spring)
	{
		bComplete = !FDreamSpring::Step(Params, Axes, 2, Dt);
		const FVector2D Offset(Axes[0].Value, Axes[1].Value);
		if (Offset.ContainsNaN()) return false;
		Widget->SetRenderOffset(Offset);
		return true;
	}
	if (Kind == ETrack::Layout)
	{
		if (Widget->GetParent() != Parent.Get() || Parent.IsStale()) return false;
		const FRect Latest = Measure(*Widget, Compose(*Widget, Base.Offset, Base.Scale));
		if (!Latest.Valid()) return false;
		if (!Latest.Center.Equals(Goal.Center) || !Latest.Size.Equals(Goal.Size))
		{
			// Rebase from the *last displayed rect*, not from an old offset applied to the resized slot.
			Start = Displayed;
			Goal = Latest;
			Duration -= FMath::Max(Elapsed, 0.f);
			Elapsed = FMath::Min(Elapsed, 0.f);
		}
	}
	Elapsed += Dt;
	bComplete = Elapsed >= Duration;
	const float Time = FMath::Clamp(Elapsed / Duration, 0.f, 1.f);
	const float Alpha = UDreamTweener::OutCubic(1, 0, Time, 1);
	switch (Kind)
	{
	case ETrack::Layout:
		Displayed = Start.Towards(Goal, Alpha);
		return Place(Displayed);
	case ETrack::Flight:
	{
		if (!From.Widget.IsValid() || !To.Widget.IsValid() || Player.IsStale() || Widget->GetParent() != Parent.Get()) return false;
		// The camera, canvas scale, and destination can all change during the flight.
		if (!Project(To.Widget.Get(), Player.Get(), Goal)) return false;
		Displayed = Start.Towards(Goal, UDreamTweener::InOutCubic(1, 0, Time, 1));
		FRect Local;
		return ToParent(Widget, Displayed, Local) && Place(Local);
	}
	case ETrack::Entry:
		Widget->SetRenderOffset(Base.Offset + Displacement * (1.0 - Alpha));
		if (bDone || !Base.Widget.IsValid()) return false;
		Widget->SetRenderOpacity(Base.Opacity * Alpha);
		return true;
	case ETrack::Mask:
	{
		if (&Widget->GetEffectiveClipMask() != &Mask) return false;
		const float Peak = Mask.Pattern == EDreamClipMaskPattern::Diamond ? 2.f
			: Mask.Pattern == EDreamClipMaskPattern::Radial ? UE_SQRT_2 : 1.f;
		Mask.Threshold = FMath::Lerp(1.f + Mask.Softness + UE_KINDA_SMALL_NUMBER,
			1.f - Peak - Mask.Softness - UE_KINDA_SMALL_NUMBER, Time);
		Widget->MarkDrivenClipMaskChanged(false);
		return true;
	}
	case ETrack::Scalar:
	case ETrack::Vector:
		if (!Material.IsValid()) return false;
		WriteParameter(FMath::Lerp(Initial, Target, Alpha));
		return true;
	default:
		return false;
	}
}

struct FDreamMotionState
{
	using FTrack = DreamMotionLocal::FTrack;
	using ETrack = DreamMotionLocal::ETrack;
	using FMotionKey = DreamMotionLocal::FMotionKey;
	using FCapture = DreamMotionLocal::FCapture;

	TWeakObjectPtr<UDreamMotion> Owner;
	TWeakObjectPtr<UDreamWidget> Clock;
	TWeakObjectPtr<UDreamTweener> Driver;
	TArray<TSharedPtr<FTrack>> Tracks;
	TMap<FMotionKey, FCapture> Captures;
	bool bAuto = true;
	bool bAdvancing = false;
	bool bRestoring = false;

	bool CanRun(UDreamWidget* Widget) const
	{
		return !bRestoring && IsValid(Widget) && Owner.IsValid() && Clock.IsValid() && Widget->GetWorld() == Clock->GetWorld();
	}

	bool Wake()
	{
		if (bAuto && !Driver.IsValid())
		{
			if (!Clock->GetWorld()) return false;
			// The manager holds the tween. Its Outer holds this controller alive until the final track is gone.
			UDreamTweener* Tween = UDreamTweenManager::UpdateCall(Owner.Get());
			if (!Tween) return false;
			Driver = Tween;
			UDreamWidget::SetWidgetTweenerAffectByGamePauseAndTimeDilation(Clock.Get(), Tween);
			Tween->OnUpdate(FDreamTweenUpdateDelegate::CreateUObject(Owner.Get(), &UDreamMotion::Advance));
			Tween->OnKill(FSimpleDelegate::CreateWeakLambda(Owner.Get(), [this, Tween]
			{
				if (Driver.Get() == Tween)
				{
					Driver.Reset();
					Owner->CancelAll();
				}
			}));
		}
		DreamMotionLocal::Live.AddUnique(Owner);
		return true;
	}

	void SleepIfIdle()
	{
		if (!Tracks.IsEmpty()) return;
		if (Captures.IsEmpty()) DreamMotionLocal::Live.RemoveSwap(Owner);
		UDreamTweener* Tween = Driver.Get();
		Driver.Reset();
		if (Tween) Tween->Kill();
	}

	void Stop(TSharedPtr<FTrack> Track, bool bComplete = false)
	{
		if (Track->bDone) return;
		Track->bDone = true;
		Tracks.RemoveSingleSwap(Track);
		TGuardValue<bool> RestoreGuard(bRestoring, true);
		Track->Restore(Owner.Get(), bComplete);
	}

	void StopMatching(TFunctionRef<bool(const FTrack&)> Predicate)
	{
		// Widget setters may notify listeners synchronously. Do not keep an array reference across them.
		TArray<TSharedPtr<FTrack>, TInlineAllocator<4>> Matches;
		for (const auto& Track : Tracks)
			if (Predicate(*Track)) Matches.Add(Track);
		for (const auto& Track : Matches) Stop(Track);
	}

	void StopMovement(UDreamWidget* Widget)
	{
		StopMatching([Widget](const FTrack& Track) { return Track.Moves() && Track.Uses(Widget); });
	}

	bool Start(const TSharedPtr<FTrack>& Track)
	{
		UDreamWidget* Widget = Track->Base.Widget.Get();
		if (!CanRun(Widget) || !Wake()) return false;
		Tracks.Add(Track);
		if (Track->Kind == ETrack::Mask)
			Widget->SetDrivenClipMask(Owner.Get(), &Track->Mask);
		bool bComplete = false;
		if (!Track->Sample(0, bComplete))
		{
			Stop(Track);
			SleepIfIdle();
			return false;
		}
		return !Track->bDone;
	}

	bool Capture(FMotionKey Key, UDreamWidget* Widget, bool bAutomatic = false)
	{
		if (!CanRun(Widget)) return false;
		const auto Rect = DreamMotionLocal::Measure(*Widget, Widget->GetRenderLocalTransform());
		if (!Rect.Valid()) return false;
		Captures.Add(Key, FCapture{Rect, Widget->GetParent(), Widget, bAutomatic});
		DreamMotionLocal::Live.AddUnique(Owner);
		return true;
	}

	bool Play(FMotionKey Key, UDreamWidget* Widget, float Duration, float Delay)
	{
		FCapture First;
		if (!CanRun(Widget) || !DreamMotionLocal::ValidTime(Duration, Delay)
			|| !Captures.RemoveAndCopyValue(Key, First) || First.Parent.IsStale() || First.Parent.Get() != Widget->GetParent()) return false;
		StopMovement(Widget);
		if (!CanRun(Widget)) return false;
		const auto Track = MakeShared<FTrack>(ETrack::Layout, Widget, Duration, Delay);
		Track->Start = Track->Displayed = First.Rect;
		Track->Goal = DreamMotionLocal::Measure(*Widget, Widget->GetRenderLocalTransform());
		if (!Track->Goal.Valid() || (First.Rect.Center.Equals(Track->Goal.Center) && First.Rect.Size.Equals(Track->Goal.Size))) return false;
		return Start(Track);
	}

	bool AnimateMaterial(UDreamWidget* Widget, UMaterialInstanceDynamic* Material, FName Parameter,
		ETrack Kind, FLinearColor Target, float Duration, float Delay);
};

UDreamMotion* UDreamMotion::Create(UDreamWidget* ClockWidget, bool bAutoTick)
{
	if (!IsValid(ClockWidget)) return nullptr;
	auto* Motion = NewObject<UDreamMotion>(ClockWidget, NAME_None, DreamUI::RuntimeObjectFlags);
	Motion->State = MakeShared<FDreamMotionState>();
	Motion->State->Owner = Motion;
	Motion->State->Clock = ClockWidget;
	Motion->State->bAuto = bAutoTick;
	return Motion;
}

void UDreamMotion::Advance(float DeltaSeconds)
{
	if (!State || State->bAdvancing || State->bRestoring || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds < 0) return;
	if (!State->Clock.IsValid())
	{
		CancelAll();
		return;
	}
	TGuardValue<bool> Guard(State->bAdvancing, true);
	const auto Snapshot = State->Tracks;
	for (const auto& Track : Snapshot)
	{
		if (Track->bDone) continue;
		bool bComplete = false;
		const bool bValid = Track->Sample(DeltaSeconds, bComplete);
		if (!bValid || bComplete) State->Stop(Track, bValid && bComplete);
	}
	State->SleepIfIdle();
}

bool UDreamMotion::IsRunning() const
{
	return State && !State->Tracks.IsEmpty();
}

void UDreamMotion::Cancel(UDreamWidget* Widget)
{
	if (!State || !Widget) return;
	State->StopMatching([Widget](const auto& Track) { return Track.Uses(Widget); });
	State->SleepIfIdle();
}

void UDreamMotion::CancelAll()
{
	if (!State) return;
	State->Captures.Reset();
	State->StopMatching([](const auto&) { return true; });
	State->SleepIfIdle();
}

void UDreamMotion::Recycle(UDreamWidget* Row)
{
	using namespace DreamMotionLocal;
	if (Live.IsEmpty() || !IsValid(Row) || IsGarbageCollecting()) return;
	Live.RemoveAllSwap([](const auto& Weak) { return !Weak.IsValid(); });
	const auto Snapshot = Live;
	for (const auto& Weak : Snapshot)
	{
		if (!Weak.IsValid()) continue;
		auto& Data = *Weak->State;
		// A GUID identifies a physical row, not the inventory item it is bound to. Explicit item keys survive.
		for (auto It = Data.Captures.CreateIterator(); It; ++It)
			if (It.Value().bAutomatic && Under(It.Value().Row.Get(), Row)) It.RemoveCurrent();
		Data.StopMatching([Row](const auto& Track) { return Track.InSubtree(Row); });
		Data.SleepIfIdle();
	}
}

void UDreamMotion::UnregisterWidget(UDreamWidget* Widget)
{
	using namespace DreamMotionLocal;
	if (Live.IsEmpty() || !Widget || IsGarbageCollecting()) return;
	const auto Snapshot = Live;
	for (const auto& Weak : Snapshot)
	{
		if (!Weak.IsValid()) continue;
		if (Weak->State->Clock.Get() == Widget) Weak->CancelAll();
		else Weak->Cancel(Widget);
	}
}

bool UDreamMotion::SpringOffset(UDreamWidget* Widget, FVector2D Target, const FDreamSpringParams& Spring)
{
	using namespace DreamMotionLocal;
	if (!State || !State->CanRun(Widget) || Target.ContainsNaN() || Target.GetAbsMax() > MAX_flt
		|| !FMath::IsFinite(Spring.Mass) || Spring.Mass <= 0 || !FMath::IsFinite(Spring.Stiffness) || Spring.Stiffness <= 0
		|| !FMath::IsFinite(Spring.Damping) || Spring.Damping < 0 || !FMath::IsFinite(Spring.RestVelocity)
		|| Spring.RestVelocity < 0 || !FMath::IsFinite(Spring.RestDistance) || Spring.RestDistance < 0) return false;
	for (const auto& Track : State->Tracks)
	{
		if (Track->Kind != ETrack::Spring || Track->Base.Widget != Widget) continue;
		Track->Params = Spring;
		Track->Axes[0].Target = static_cast<float>(Target.X);
		Track->Axes[1].Target = static_cast<float>(Target.Y);
		return true;
	}
	const FVector2D Current = Widget->GetRenderOffset();
	State->StopMovement(Widget);
	if (!State->CanRun(Widget)) return false;
	const auto Track = MakeShared<FTrack>(ETrack::Spring, Widget);
	Track->Params = Spring;
	Track->Axes[0].Value = static_cast<float>(Current.X);
	Track->Axes[1].Value = static_cast<float>(Current.Y);
	Track->Axes[0].Target = static_cast<float>(Target.X);
	Track->Axes[1].Target = static_cast<float>(Target.Y);
	return State->Start(Track);
}

FVector2D UDreamMotion::GetSpringVelocity(UDreamWidget* Widget) const
{
	if (State && Widget)
		for (const auto& Track : State->Tracks)
			if (Track->Kind == DreamMotionLocal::ETrack::Spring && Track->Base.Widget == Widget)
				return {Track->Axes[0].Velocity, Track->Axes[1].Velocity};
	return FVector2D::ZeroVector;
}

void UDreamMotion::ClearCaptures()
{
	if (!State) return;
	State->Captures.Reset();
	State->SleepIfIdle();
}

int32 UDreamMotion::CaptureChildren(UDreamWidget* Panel)
{
	using namespace DreamMotionLocal;
	if (!State || !State->CanRun(Panel)) return 0;
	ClearCaptures();
	TSet<FMotionKey> Seen;
	for (UDreamWidget* Child : Panel->GetChildren())
	{
		if (!IsValid(Child) || !Child->GetWidgetActive()) continue;
		const FMotionKey Key = FMotionKey::Child(Child);
		bool bDuplicate;
		Seen.Add(Key, &bDuplicate);
		if (bDuplicate) State->Captures.Remove(Key);
		else State->Capture(Key, Child, true);
	}
	return State->Captures.Num();
}

int32 UDreamMotion::PlayChildren(UDreamWidget* Panel, float Duration, float Stagger)
{
	using namespace DreamMotionLocal;
	if (!State || !State->CanRun(Panel) || !ValidTime(Duration, Stagger)) return 0;
	const TArray<UDreamWidget*> Children = Panel->GetChildren();
	TMap<FMotionKey, int32> Counts;
	for (UDreamWidget* Child : Children)
		if (IsValid(Child) && Child->GetWidgetActive()) ++Counts.FindOrAdd(FMotionKey::Child(Child));
	int32 Count = 0;
	for (UDreamWidget* Child : Children)
	{
		if (!IsValid(Child) || Child->GetParent() != Panel || !Child->GetWidgetActive()) continue;
		const FMotionKey Key = FMotionKey::Child(Child);
		if (Counts.FindRef(Key) == 1 && State->Play(Key, Child, Duration, Count * Stagger)) ++Count;
	}
	ClearCaptures();
	return Count;
}

bool UDreamMotion::CaptureItem(FName ItemKey, UDreamWidget* Widget)
{
	return State && !ItemKey.IsNone() && State->Capture({FGuid(), ItemKey, nullptr}, Widget);
}

bool UDreamMotion::PlayItem(FName ItemKey, UDreamWidget* Widget, float Duration, float Delay)
{
	if (!State || ItemKey.IsNone()) return false;
	const bool bStarted = State->Play({FGuid(), ItemKey, nullptr}, Widget, Duration, Delay);
	State->SleepIfIdle();
	return bStarted;
}

bool UDreamMotion::CaptureModel(UObject* Item, UDreamWidget* Row)
{
	return State && IsValid(Item) && State->Capture({FGuid(), NAME_None, Item}, Row);
}

bool UDreamMotion::PlayModel(UObject* Item, UDreamWidget* Row, float Duration, float Delay)
{
	if (!State || !IsValid(Item)) return false;
	const bool bStarted = State->Play({FGuid(), NAME_None, Item}, Row, Duration, Delay);
	State->SleepIfIdle();
	return bStarted;
}

int32 UDreamMotion::StaggerIn(UDreamWidget* Panel, FVector2D Offset, float Duration, float Stagger)
{
	using namespace DreamMotionLocal;
	if (!State || !State->CanRun(Panel) || !ValidTime(Duration, Stagger) || Offset.ContainsNaN()) return 0;
	int32 Count = 0;
	const TArray<UDreamWidget*> Children = Panel->GetChildren();
	for (UDreamWidget* Child : Children)
	{
		if (!IsValid(Child) || Child->GetParent() != Panel || !Child->GetWidgetActive()) continue;
		State->StopMovement(Child);
		if (!State->CanRun(Child)) continue;
		const auto Track = MakeShared<FTrack>(ETrack::Entry, Child, Duration, Count * Stagger);
		Track->Displacement = Offset;
		if (State->Start(Track)) ++Count;
	}
	return Count;
}

bool UDreamMotion::ProjectBounds(UDreamWidget* Widget, FVector2D& MinPixel, FVector2D& MaxPixel, APlayerController* Player)
{
	MinPixel = MaxPixel = FVector2D::ZeroVector;
	UDreamCanvas* Canvas = IsValid(Widget) ? Widget->GetRootCanvas() : nullptr;
	if (!IsValid(Canvas)) return false;
	const bool bScreen = Canvas->IsRenderToScreenSpace();
	if (!bScreen)
	{
		if (!Canvas->IsRenderToWorldSpace()) return false;
		if (!Player) Player = Widget->GetOwningPlayer();
		if (!IsValid(Player) || Player->GetWorld() != Widget->GetWorld()) return false;
	}
	const FMatrix Matrix = Widget->GetWorldMatrix();
	const FVector2D Origin = Widget->GetLocalSpaceLeftBottomPoint();
	const FVector2D Size = Widget->GetSize();
	if (Size.X <= 0 || Size.Y <= 0) return false;
	FBox2D Bounds(ForceInit);
	for (int32 I = 0; I < 4; ++I)
	{
		const FVector4 Point = Matrix.TransformPosition(FVector(0, Origin.X + ((I & 1) ? Size.X : 0),
			Origin.Y + ((I & 2) ? Size.Y : 0)));
		if (Point.W <= UE_SMALL_NUMBER) return false;
		const FVector World = FVector(Point) / Point.W;
		FVector2D Pixel;
		if (bScreen)
		{
			FVector2D Position;
			if (!Canvas->Project3DToScreen(World, Position) || !Canvas->ConvertPositionFromCanvasToViewport(Position, Pixel)) return false;
		}
		else if (!Player->ProjectWorldLocationToScreen(World, Pixel, false)) return false;
		if (Pixel.ContainsNaN()) return false;
		Bounds += Pixel;
	}
	if (Bounds.GetSize().GetMin() <= UE_SMALL_NUMBER) return false;
	MinPixel = Bounds.Min;
	MaxPixel = Bounds.Max;
	return true;
}

bool UDreamMotion::SharedElement(UDreamWidget* From, UDreamWidget* To, UDreamWidget* Proxy,
	float Duration, APlayerController* Player)
{
	using namespace DreamMotionLocal;
	if (!State || !State->CanRun(From) || !State->CanRun(To) || !State->CanRun(Proxy) || !ValidTime(Duration, 0)
		|| Under(Proxy, From) || Under(Proxy, To) || Under(From, Proxy) || Under(To, Proxy) || Under(From, To) || Under(To, From)
		|| !Proxy->GetWidgetActiveInHierarchy() || (Player && !IsValid(Player))) return false;
	FRect First, Last, Local;
	if (!Project(From, Player, First) || !Project(To, Player, Last) || !ToParent(Proxy, First, Local)) return false;
	for (const auto& Previous : State->Tracks)
		if (Previous->Kind == ETrack::Flight && Previous->Base.Widget == Proxy) First = Previous->Displayed;
	State->StopMovement(Proxy);
	State->StopMovement(From);
	State->StopMovement(To);
	if (!State->CanRun(Proxy) || !State->CanRun(From) || !State->CanRun(To)) return false;
	const auto Track = MakeShared<FTrack>(ETrack::Flight, Proxy, Duration);
	Track->From.Read(From);
	Track->To.Read(To);
	Track->Start = First;
	Track->Goal = Last;
	Track->Player = Player;
	if (!State->Start(Track)) return false;
	for (UDreamWidget* Endpoint : {From, To})
	{
		if (Track->bDone || !IsValid(Endpoint)) break;
		Endpoint->SetRenderOpacity(0);
		if (!Track->bDone && IsValid(Endpoint) && Endpoint->GetVisibility() != EDreamWidgetVisibility::Hidden
			&& Endpoint->GetVisibility() != EDreamWidgetVisibility::Collapsed)
			Endpoint->SetVisibility(EDreamWidgetVisibility::HitTestInvisible);
	}
	if (!Track->bDone && IsValid(Proxy)) Proxy->SetVisibility(EDreamWidgetVisibility::HitTestInvisible);
	if (!Track->bDone && IsValid(Proxy)) Proxy->SetRenderOpacity(1);
	if (!IsValid(Proxy) || !IsValid(From) || !IsValid(To)) State->Stop(Track);
	return !Track->bDone;
}

bool UDreamMotion::Reveal(UDreamWidget* Widget, EDreamClipMaskPattern Pattern, float Duration, float Softness, float Delay)
{
	using namespace DreamMotionLocal;
	if (!State || !State->CanRun(Widget) || !ValidTime(Duration, Delay) || !FMath::IsFinite(Softness)) return false;
	State->StopMatching([Widget](const auto& Track) { return Track.Kind == ETrack::Mask && Track.Base.Widget == Widget; });
	if (!State->CanRun(Widget) || Widget->IsClipMaskDriven()) return false;
	const auto Track = MakeShared<FTrack>(ETrack::Mask, Widget, Duration, Delay);
	Track->Mask.Source = EDreamClipMaskSource::Procedural;
	Track->Mask.Pattern = Pattern;
	Track->Mask.bReverse = true;
	Track->Mask.Softness = FMath::Clamp(Softness, 0.f, 0.5f);
	Track->Mask.HitTest = EDreamClipMaskHitTest::Mask;
	return State->Start(Track);
}

bool FDreamMotionState::AnimateMaterial(UDreamWidget* Widget, UMaterialInstanceDynamic* Material,
	FName Parameter, ETrack Kind, FLinearColor Target, float Duration, float Delay)
{
	if (!CanRun(Widget) || !IsValid(Material) || Parameter.IsNone() || !DreamMotionLocal::ValidTime(Duration, Delay)
		|| !FMath::IsFinite(Target.R) || !FMath::IsFinite(Target.G) || !FMath::IsFinite(Target.B) || !FMath::IsFinite(Target.A)) return false;
	const auto Track = MakeShared<FTrack>(Kind, Widget, Duration, Delay);
	Track->Material = Material;
	Track->Parameter = Parameter;
	Track->Target = Target;
	const FHashedMaterialParameterInfo Info(Parameter);
	if (Kind == ETrack::Scalar ? !Material->GetScalarParameterValue(Info, Track->Initial.R)
		: !Material->GetVectorParameterValue(Info, Track->Initial)) return false;
	StopMatching([&](const FTrack& Other)
	{
		return Other.Kind == Kind && Other.Material == Material && Other.Parameter == Parameter;
	});
	return Start(Track);
}

bool UDreamMotion::MaterialScalar(UDreamWidget* Widget, UMaterialInstanceDynamic* Material, FName Parameter,
	float Target, float Duration, float Delay)
{
	return State && State->AnimateMaterial(Widget, Material, Parameter, DreamMotionLocal::ETrack::Scalar,
		FLinearColor(Target, 0, 0), Duration, Delay);
}

bool UDreamMotion::MaterialVector(UDreamWidget* Widget, UMaterialInstanceDynamic* Material, FName Parameter,
	FLinearColor Target, float Duration, float Delay)
{
	return State && State->AnimateMaterial(Widget, Material, Parameter, DreamMotionLocal::ETrack::Vector, Target, Duration, Delay);
}
