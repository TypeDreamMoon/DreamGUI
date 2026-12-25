// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Core/Components/DreamRectAnimation.h"

#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamRectBlock.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIManager.h"
#include "DreamUIRender/DreamUIRectAnimation.h"
#include "RHIGlobals.h"
#include "RenderingThread.h"

namespace DreamRectAnimationLocal
{
	FColor Unpack(uint32 InColor)
	{
		return FColor(uint8(InColor >> 24), uint8(InColor >> 16), uint8(InColor >> 8), uint8(InColor));
	}

	// The same expression as the vertex shader. Sampled on demand for hit tests and non-instanced blocks.
	FDreamRectPose Evaluate(const FDreamUIRectAnimationFrame& Frame, const FDreamUIRectAnimationBinding& Binding)
	{
		const FVector4f& Motion = Binding.Motion;
		const float DriftWeight = 2.f * Motion.Y - 1.f;
		const float PosePhase = Motion.X + Frame.Phase.Z + Frame.Phase.W * DriftWeight;
		float Sine, Cosine;
		FMath::SinCos(&Sine, &Cosine, PosePhase);
		FDreamRectPose Pose;
		Pose.Angle = Frame.Angle.X * Motion.Z + Frame.Angle.Y * Motion.X + Frame.Angle.Z * Cosine + Frame.Angle.W;
		Pose.Scale = Frame.Wave.X + Frame.Wave.Y * (.5f + .5f * Sine);
		for (int32 I = 0; I < 4; ++I)
		{
			if (Frame.OverrideIds[I] == uint32(Motion.W))
			{
				Pose.Color = Unpack(Frame.OverrideColors[I]);
				return Pose;
			}
		}
		const FVector2f Center(Frame.Pulse.X, Frame.Pulse.Y);
		if (Frame.Pulse.W > 0.f && FMath::Abs((Binding.Position - Center).Size() - Frame.Pulse.Z) < Frame.Pulse.W)
		{
			Pose.Color = Unpack(Frame.PulseColor);
			return Pose;
		}
		const float ColorPhase = Motion.X + Frame.Phase.X + Frame.Phase.Y * DriftWeight;
		const float Crest = .5f + .5f * (ColorPhase == PosePhase ? Sine : FMath::Sin(ColorPhase));
		const float Value = Frame.Wave.Z + Frame.Wave.W * Crest * Crest + Frame.PaletteRange.X * Motion.Y;
		const int32 Index = int32(FMath::Clamp(Value, 0.f, 1.f) * Frame.PaletteRange.Y);
		Pose.Color = Unpack(Frame.Palette[Index / 4][Index % 4]);
		return Pose;
	}
}

struct FDreamRectAnimationData : TSharedFromThis<FDreamRectAnimationData>
{
	struct FEntry
	{
		FDreamUIRectAnimationBinding Binding;
		FVector OriginalScale;
		FRotator OriginalRotation;
		FColor OriginalColor;
		TWeakObjectPtr<UDreamUIManagerWorldSubsystem> HitManager;
	};

	FDreamRectAnimationParameters Parameters;
	FDreamUIRectAnimationFrame Frame;
	float Time = 0.f;
	TMap<TWeakObjectPtr<UDreamRectBlock>, FEntry> Entries;
	TSet<TWeakObjectPtr<UDreamRectBlock>> CpuFaces;
	uint32 NextId = 1;
	uint64 Revision = 0;
	bool bResetting = false;
	TMap<TWeakObjectPtr<UDreamUIManagerWorldSubsystem>, int32> HitManagers;

	void RemoveHitManager(FEntry& Entry)
	{
		if (int32* Count = HitManagers.Find(Entry.HitManager))
		{
			if (auto* Manager = Entry.HitManager.Get())
			{
				Manager->BumpHitTestPose();
			}
			if (--*Count == 0)
			{
				HitManagers.Remove(Entry.HitManager);
			}
		}
		Entry.HitManager.Reset();
	}
	TSharedPtr<FDreamUIRectAnimationState, ESPMode::ThreadSafe> RenderState;

	void Publish()
	{
		if (RenderState && Entries.Num() > CpuFaces.Num())
		{
			// Publish once for the whole group. An RDG pass already recording keeps its own immutable frame.
			ENQUEUE_RENDER_COMMAND(DreamUIRectClock)(
				[State = RenderState, Snapshot = MakeShared<FDreamUIRectAnimationFrame, ESPMode::ThreadSafe>(Frame)](FRHICommandListImmediate&)
				{
					State->Current = Snapshot;
				});
		}
	}

	FDreamRectAnimationData()
	{
		Frame.Palette[0].X = FColor::White.ToPackedRGBA();
	}

	void UpdateClock(bool bScaleChanged = false)
	{
		const FVector4f PreviousPhase = Frame.Phase;
		const FVector4f PreviousAngle = Frame.Angle;
		const float PoseTime = Parameters.FrozenPoseTime.Get(Time);
		const auto Drift = [this](float T) { return Parameters.DriftAmplitude * FMath::Sin(T * Parameters.DriftRate); };
		Frame.Phase = FVector4f(Time * Parameters.PhaseRate, Drift(Time), PoseTime * Parameters.PhaseRate, Drift(PoseTime));
		Frame.Angle = FVector4f(Parameters.AngleWeight, Parameters.AnglePhase, Parameters.AngleCosine, PoseTime * Parameters.AngleRate);
		// A pointer held over a moving edge needs a fresh exact trace, even if no widget setter ran.
		// One bump per affected world; no bounds in either spatial index moved. A colour-only frame is idle.
		const bool bPosePhaseMoved = PreviousPhase.Z != Frame.Phase.Z || PreviousPhase.W != Frame.Phase.W;
		if (bScaleChanged || PreviousAngle != Frame.Angle
			|| (bPosePhaseMoved && (Parameters.AngleCosine != 0.f || Parameters.ScaleCrest != 0.f)))
		{
			for (const auto& Pair : HitManagers)
			{
				if (auto* Manager = Pair.Key.Get())
				{
					Manager->BumpHitTestPose();
				}
			}
		}
	}

	void ApplyCpu(UDreamRectBlock* Face, const FEntry& Entry) const
	{
		// A transform listener can synchronously destroy, unbind or rebind this face. Keep only values
		// across a setter, never a map entry or an assumption that the next write is still ours.
		const TWeakObjectPtr<UDreamRectBlock> Weak = Face;
		const auto StillBound = [Owner = AsShared(), Weak, Id = Entry.Binding.Motion.W, Version = Revision]()
		{
			const FEntry* Current = Owner->Entries.Find(Weak);
			return Owner->Revision == Version && Weak.IsValid() && Current && Current->Binding.Motion.W == Id;
		};
		const FDreamRectPose Pose = DreamRectAnimationLocal::Evaluate(Frame, Entry.Binding);
		UDreamWidget* Widget = Face->GetWidget();
		Widget->SetRenderTransformAngle(Pose.Angle);
		if (StillBound())
		{
			Widget->SetRenderScale(FVector(1., Pose.Scale, Pose.Scale));
			if (StillBound())
			{
				Face->SetColor(Pose.Color);
			}
		}
	}

	void ApplyFrame()
	{
		Publish();
		if (CpuFaces.IsEmpty())
		{
			return;
		}
		const auto Owner = AsShared();
		const uint64 Version = ++Revision;
		const uint32 EndId = NextId;
		for (const TWeakObjectPtr<UDreamRectBlock>& Weak : CpuFaces.Array())
		{
			if (Owner->Revision != Version)
			{
				break; // reset or a newer frame entered during a callback
			}
			const FEntry* Entry = Entries.Find(Weak);
			if (Weak.IsValid() && Entry && uint32(Entry->Binding.Motion.W) < EndId)
			{
				ApplyCpu(Weak.Get(), *Entry);
			}
		}
	}

	void Unbind(UDreamRectBlock* Face)
	{
		FEntry Entry;
		if (!Entries.RemoveAndCopyValue(Face, Entry))
		{
			return;
		}
		CpuFaces.Remove(Face);
		RemoveHitManager(Entry);
		for (int32 I = 0; I < 4; ++I)
		{
			if (Frame.OverrideIds[I] == uint32(Entry.Binding.Motion.W))
			{
				Frame.OverrideIds[I] = 0;
			}
		}
		// Keep the binding reserved until all three original values have been restored.
		Face->VertexAnimation.Reset();
		const TWeakObjectPtr<UDreamRectBlock> Weak = Face;
		if (UDreamWidget* Widget = Face->GetWidget(); IsValid(Widget))
		{
			if (Entry.Binding.State && Face->IsRegistered())
			{
				Face->MarkVerticesDirty();
			}
			Widget->SetRenderRotation(Entry.OriginalRotation);
			if (Weak.IsValid() && IsValid(Widget))
			{
				Widget->SetRenderScale(Entry.OriginalScale);
				if (Weak.IsValid())
				{
					Face->SetColor(Entry.OriginalColor);
				}
			}
		}
		if (Weak.IsValid())
		{
			Face->AnimationGroup.Reset();
		}
	}
};

FDreamRectAnimation::FDreamRectAnimation()
	: Data(MakeShared<FDreamRectAnimationData>())
{
	SetParameters({});
}

FDreamRectAnimation::~FDreamRectAnimation()
{
	Reset();
}

bool FDreamRectAnimation::SetPalette(TConstArrayView<FColor> InPalette)
{
	if (InPalette.IsEmpty() || InPalette.Num() > 256)
	{
		return false;
	}
	Data->Frame.PaletteRange.Y = float(InPalette.Num() - 1);
	for (int32 I = 0; I < InPalette.Num(); ++I)
	{
		Data->Frame.Palette[I / 4][I % 4] = InPalette[I].ToPackedRGBA();
	}
	Data->ApplyFrame();
	return true;
}

bool FDreamRectAnimation::SetParameters(const FDreamRectAnimationParameters& P)
{
	const float EndScale = P.ScaleBase + P.ScaleCrest;
	if (!(P.ScaleBase > 0.f && P.ScaleBase <= 1.f && EndScale > 0.f && EndScale <= 1.f)
		|| !FMath::IsFinite(P.PhaseRate) || !FMath::IsFinite(P.DriftAmplitude) || !FMath::IsFinite(P.DriftRate)
		|| !FMath::IsFinite(P.AngleWeight) || !FMath::IsFinite(P.AnglePhase) || !FMath::IsFinite(P.AngleCosine)
		|| !FMath::IsFinite(P.AngleRate) || !FMath::IsFinite(P.FrozenPoseTime.Get(0.f))
		|| !FMath::IsFinite(P.ValueBase) || !FMath::IsFinite(P.ValueCrestSquared) || !FMath::IsFinite(P.ValueBias))
	{
		return false;
	}
	const bool bScaleChanged = Data->Parameters.ScaleBase != P.ScaleBase || Data->Parameters.ScaleCrest != P.ScaleCrest;
	Data->Parameters = P;
	Data->Frame.Wave = FVector4f(P.ScaleBase, P.ScaleCrest, P.ValueBase, P.ValueCrestSquared);
	Data->Frame.PaletteRange.X = P.ValueBias;
	Data->UpdateClock(bScaleChanged);
	Data->ApplyFrame();
	return true;
}

bool FDreamRectAnimation::Bind(UDreamRectBlock* InFace, const FDreamRectAnimationItem& InItem)
{
	if (Data->bResetting || !IsValid(InFace) || !InFace->IsRegistered() || InFace->AnimationGroup.IsValid() || Data->NextId > (1u << 24)
		|| !FMath::IsFinite(InItem.Phase) || !FMath::IsFinite(InItem.Angle) || !FMath::IsFinite(InItem.Bias)
		|| InItem.Position.ContainsNaN())
	{
		return false;
	}
	UDreamWidget* Widget = InFace->GetWidget();
	if (!IsValid(Widget) || !Widget->HasRegistered() || Widget->GetVisual() != InFace)
	{
		return false;
	}

	FDreamRectAnimationData::FEntry& Entry = Data->Entries.Add(InFace);
	Entry.OriginalRotation = Widget->GetRenderRotation();
	Entry.OriginalScale = Widget->GetRenderScale();
	Entry.OriginalColor = InFace->GetColor();
	Entry.Binding.Motion = FVector4f(InItem.Phase, InItem.Bias, InItem.Angle, float(Data->NextId++));
	Entry.Binding.Position = InItem.Position;
	InFace->AnimationGroup = Data;
	if (InFace->CanAnimateRectOnGpu())
	{
		if (!Data->RenderState)
		{
			Data->RenderState = MakeShared<FDreamUIRectAnimationState, ESPMode::ThreadSafe>();
		}
		Entry.Binding.State = Data->RenderState;
		if (auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Widget->GetWorld()))
		{
			Entry.HitManager = Manager;
			++Data->HitManagers.FindOrAdd(Entry.HitManager);
			Manager->BumpHitTestPose();
		}
		InFace->VertexAnimation = MakeShared<FDreamUIRectAnimationBinding, ESPMode::ThreadSafe>(Entry.Binding);
		InFace->SetColor(FColor::White);
		InFace->MarkVerticesDirty();
		if (GetGpuCount() == 1)
		{
			Data->Publish();
		}
	}
	else
	{
		Data->CpuFaces.Add(InFace);
		Data->ApplyCpu(InFace, Entry);
	}
	return true;
}

void FDreamRectAnimation::Unbind(UDreamRectBlock* InFace)
{
	if (IsValid(InFace))
	{
		Data->Unbind(InFace);
	}
}

void FDreamRectAnimation::Reset()
{
	if (Data->bResetting)
	{
		return;
	}
	const auto Owner = Data;
	TGuardValue<bool> Resetting(Owner->bResetting, true);
	++Owner->Revision;
	TArray<TWeakObjectPtr<UDreamRectBlock>> Faces;
	Owner->Entries.GenerateKeyArray(Faces);
	for (const TWeakObjectPtr<UDreamRectBlock>& Weak : Faces)
	{
		if (UDreamRectBlock* Face = Weak.Get())
		{
			Owner->Unbind(Face);
		}
	}
	Owner->Entries.Reset();
	Owner->CpuFaces.Reset();
	Owner->HitManagers.Reset();
	Owner->Frame.OverrideIds = FUintVector4(0);
	Owner->NextId = 1;
	Owner->RenderState.Reset();
}

void FDreamRectAnimation::SetFrame(float InTime, const FDreamRectPulse& InPulse)
{
	if (!FMath::IsFinite(InTime) || InPulse.Center.ContainsNaN() || !FMath::IsFinite(InPulse.Radius) || !FMath::IsFinite(InPulse.HalfWidth))
	{
		return;
	}
	Data->Time = InTime;
	Data->Frame.Pulse = FVector4f(InPulse.Center.X, InPulse.Center.Y, InPulse.Radius, InPulse.HalfWidth);
	Data->Frame.PulseColor = InPulse.Color.ToPackedRGBA();
	Data->UpdateClock();
	Data->ApplyFrame();
}

bool FDreamRectAnimation::SetOverride(UDreamRectBlock* InFace, TOptional<FColor> InColor)
{
	const FDreamRectAnimationData::FEntry* Entry = Data->Entries.Find(InFace);
	if (!Entry || !IsValid(InFace))
	{
		return false;
	}
	const uint32 Id = uint32(Entry->Binding.Motion.W);
	int32 Slot = INDEX_NONE;
	for (int32 I = 0; I < 4; ++I)
	{
		if (Data->Frame.OverrideIds[I] == Id)
		{
			Slot = I;
			break;
		}
		if (Data->Frame.OverrideIds[I] == 0 && InColor.IsSet())
		{
			Slot = I;
		}
	}
	if (Slot == INDEX_NONE)
	{
		return !InColor.IsSet();
	}
	if (Entry->Binding.State && InColor.IsSet() && Data->Frame.OverrideIds[Slot] == Id
		&& Data->Frame.OverrideColors[Slot] == InColor->ToPackedRGBA())
	{
		return true;
	}
	Data->Frame.OverrideIds[Slot] = InColor.IsSet() ? Id : 0;
	Data->Frame.OverrideColors[Slot] = InColor.IsSet() ? InColor->ToPackedRGBA() : 0;
	if (Entry->Binding.State)
	{
		Data->Publish();
	}
	else
	{
		Data->ApplyCpu(InFace, *Entry);
	}
	return true;
}

bool FDreamRectAnimation::Sample(const UDreamRectBlock* InFace, FDreamRectPose& OutPose) const
{
	const FDreamRectAnimationData::FEntry* Entry = Data->Entries.Find(const_cast<UDreamRectBlock*>(InFace));
	if (!Entry)
	{
		return false;
	}
	OutPose = DreamRectAnimationLocal::Evaluate(Data->Frame, Entry->Binding);
	return true;
}

int32 FDreamRectAnimation::GetGpuCount() const
{
	return Data->Entries.Num() - Data->CpuFaces.Num();
}

int32 FDreamRectAnimation::GetCpuCount() const
{
	return Data->CpuFaces.Num();
}

bool UDreamRectBlock::CanAnimateRectOnGpu() const
{
	const UDreamWidget* Widget = GetWidget();
	if (GUsingNullRHI || GetClass() != StaticClass() || !IsRectInstanceEligible()
		|| GetRaycastType() != EDreamVisualRaycastType::Rect || GetEnableOuterShadow()
		|| Widget->GetChildrenCount() != 0 || Widget->HasRenderTransform()
		|| !(Widget->GetWidth() > UE_SMALL_NUMBER && Widget->GetHeight() > UE_SMALL_NUMBER)
		|| Widget->GetClipping() == EDreamWidgetClipping::ClipToBounds
		|| Widget->GetClipping() == EDreamWidgetClipping::ClipToBoundsWithoutIntersecting
		|| Widget->IsClipMaskDriven()
		|| Widget->HasPerspectiveApplied() || Widget->HasShearApplied() || Widget->GetPixelSnappingInHierarchy()
		|| Widget->GetPivot() != FVector2D(.5, .5) || Widget->GetRenderTransformPivot() != FVector2D(.5, .5)
		|| GetFinalTintColor() != FColor::White)
	{
		return false;
	}
	// A clip-to-below sibling reads this widget's real transform and alpha. The first valid sibling above
	// us determines whether any layer can use us as an underlay (a run shares its first unclipped base).
	if (!Widget->GetClipToBelow() && Widget->GetParent())
	{
		const TArray<UDreamWidget*>& Siblings = Widget->GetParent()->GetChildren();
		int32 Index = Widget->GetSiblingIndex();
		if (!Siblings.IsValidIndex(Index) || Siblings[Index] != Widget)
		{
			Index = Siblings.IndexOfByKey(Widget);
		}
		for (++Index; Index < Siblings.Num(); ++Index)
		{
			if (const UDreamWidget* Above = Siblings[Index]; IsValid(Above))
			{
				if (Above->GetClipToBelow())
				{
					return false;
				}
				break;
			}
		}
	}
	// An idle render target would keep its old pixels while the shared clock advances. Use ordinary
	// setters to wake automatic targets, and leave manually requested updates under their owner's control.
	const UDreamCanvas* Canvas = Widget->GetRenderCanvas();
	if (Canvas->GetDrawCallRebuildSuspended())
	{
		// A partial change of clock would have to split a draw call. Frozen lists can refresh only vertices.
		return false;
	}
	if (Canvas->GetActualRenderMode() == EDreamRenderMode::RenderTarget)
	{
		const UDreamCanvas* Target = Canvas->GetForceRenderToTarget() ? Canvas : Widget->GetRootCanvas();
		if (!Target || Target->GetRenderTargetUpdateMode() != EDreamCanvasRenderTargetUpdateMode::Always)
		{
			return false;
		}
	}
	const FVector Scale = Widget->GetWorldTransform().GetScale3D();
	return Scale.Y > UE_SMALL_NUMBER && FMath::IsNearlyEqual(Scale.Y, Scale.Z);
}

void UDreamRectBlock::CheckRectAnimation()
{
	// A changed material, modifier, canvas or snapping setting can revoke instancing. Continue from the same
	// sample on the CPU; never keep an animated hit rectangle over unanimated fallback geometry.
	if (VertexAnimation && !CanAnimateRectOnGpu())
	{
		VertexAnimation.Reset();
		if (TSharedPtr<FDreamRectAnimationData> Group = AnimationGroup.Pin())
		{
			FDreamRectAnimationData::FEntry& Entry = Group->Entries.FindChecked(this);
			Entry.Binding.State.Reset();
			Group->RemoveHitManager(Entry);
			Group->CpuFaces.Add(this);
			MarkVerticesDirty();
			Group->ApplyCpu(this, Entry);
		}
	}
}

FVector UDreamRectBlock::UndoRectAnimation(const FVector& Point) const
{
	if (TSharedPtr<FDreamRectAnimationData> Group = AnimationGroup.Pin())
	{
		const FDreamRectPose Pose = DreamRectAnimationLocal::Evaluate(Group->Frame, *VertexAnimation);
		// Positive roll turns +Y towards -Z. The ray has crossed the original plane, so undo only its in-plane pose.
		float Sine, Cosine;
		FMath::SinCos(&Sine, &Cosine, FMath::DegreesToRadians(FMath::Fmod(Pose.Angle, 360.f)));
		return FVector(Point.X, (Point.Y * Cosine - Point.Z * Sine) / Pose.Scale, (Point.Y * Sine + Point.Z * Cosine) / Pose.Scale);
	}
	return Point;
}

void UDreamRectBlock::GetGeometryBoundsInLocalSpace(FVector2D& OutMinPoint, FVector2D& OutMaxPoint) const
{
	Super::GetGeometryBoundsInLocalSpace(OutMinPoint, OutMaxPoint);
	if (VertexAnimation)
	{
		// Draw ordering and culling must cover every pose including the soft edge. Exact pointer testing still
		// uses the original width, height and corner radii; the widget sphere already bounds this centred rotation.
		const double Radius = FMath::Max(OutMinPoint.Size(), OutMaxPoint.Size());
		OutMaxPoint = FVector2D(Radius, Radius);
		OutMinPoint = -OutMaxPoint;
	}
}

void UDreamRectBlock::GetGeometryBounds3DInLocalSpace(FVector& OutMinPoint, FVector& OutMaxPoint) const
{
	Super::GetGeometryBounds3DInLocalSpace(OutMinPoint, OutMaxPoint);
	if (VertexAnimation)
	{
		FVector2D Min, Max;
		GetGeometryBoundsInLocalSpace(Min, Max);
		OutMinPoint = FVector(OutMinPoint.X, Min.X, Min.Y);
		OutMaxPoint = FVector(OutMaxPoint.X, Max.X, Max.Y);
	}
}

void UDreamRectBlock::DetachRectAnimation()
{
	if (TSharedPtr<FDreamRectAnimationData> Group = AnimationGroup.Pin())
	{
		Group->Unbind(this);
	}
}
