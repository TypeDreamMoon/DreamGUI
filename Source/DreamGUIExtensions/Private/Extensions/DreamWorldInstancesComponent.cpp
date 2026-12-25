// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Extensions/DreamWorldInstancesComponent.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace DreamWorldInstancesLocal
{
	constexpr int32 Track = static_cast<int32>(EDreamWorldInstancePart::Track);
	constexpr int32 Fill = static_cast<int32>(EDreamWorldInstancePart::Fill);
	constexpr int32 Icon = static_cast<int32>(EDreamWorldInstancePart::Icon);
	constexpr int32 FloatCount = 10;
	constexpr uint8 AllParts = 7;

	bool Wants(const FDreamWorldBatchItem& Item, int32 Part)
	{
		if (Item.Shape == EDreamWorldBatchShape::Icon)
		{
			return Part == Icon;
		}
		return Part == Track || (Part == Fill && Item.Progress > 0.0f);
	}

	FTransform InstanceTransform(const FDreamWorldBatchItem& Item, int32 Part)
	{
		const double Fraction = Part == Fill ? Item.Progress : 1.0;
		const FVector Offset(Part == Fill ? -0.11 : 0.0, (Fraction - 1.0) * Item.Size.X * 0.5, 0.0);
		const FVector Size(0.001, Item.Size.X * Fraction * 0.01, Item.Size.Y * 0.01);
		return FTransform(Item.LocalTransform.GetRotation(), Item.LocalTransform.TransformPosition(Offset),
			Item.LocalTransform.GetScale3D() * Size);
	}

	void Pack(const FDreamWorldBatchItem& Item, int32 Part, float* Out)
	{
		const FLinearColor Tint = FLinearColor::FromSRGBColor(Part == Track ? Item.TrackColor : Item.Color);
		Out[0] = Tint.R;
		Out[1] = Tint.G;
		Out[2] = Tint.B;
		Out[3] = Tint.A;
		Out[4] = static_cast<float>(Item.UVMin.X);
		Out[5] = static_cast<float>(Item.UVMin.Y);
		Out[6] = static_cast<float>(Item.UVMax.X);
		Out[7] = static_cast<float>(Item.UVMax.Y);
		Out[8] = Part == Fill ? Item.Progress : 1.0f;
		Out[9] = static_cast<float>(Part);
	}

	uint8 ChangedParts(const FDreamWorldBatchItem& Old, const FDreamWorldBatchItem& Item)
	{
		if (Old.Shape != Item.Shape || Old.Size != Item.Size || !Old.LocalTransform.Equals(Item.LocalTransform, 0.0)
			|| Old.UVMin != Item.UVMin || Old.UVMax != Item.UVMax)
		{
			return AllParts;
		}
		if (Item.Shape == EDreamWorldBatchShape::Icon)
		{
			return Old.Color != Item.Color ? 1 << Icon : 0;
		}
		uint8 Dirty = Old.TrackColor != Item.TrackColor ? 1 << Track : 0;
		if (Old.Color != Item.Color || Old.Progress != Item.Progress)
		{
			Dirty |= 1 << Fill;
		}
		return Dirty;
	}
}

UDreamWorldInstancesComponent::UDreamWorldInstancesComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	// This module loads at PostConfigInit. Resolve assets only when a game first supplies markers.
	DefaultMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube")));
	DefaultMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")));
}

void UDreamWorldInstancesComponent::CreateStreams()
{
	if (!Streams.IsEmpty() || !IsRegistered() || !IsValid(GetOwner()) || !GetWorld() || !GetWorld()->IsGameWorld()
		|| GetWorld()->bIsTearingDown || GetWorld()->GetNetMode() == NM_DedicatedServer || Records.IsEmpty())
	{
		return;
	}
	UStaticMesh* MeshAsset = InstanceMesh ? InstanceMesh.Get() : DefaultMesh.LoadSynchronous();
	UMaterialInterface* BaseMaterial = InstanceMaterial ? InstanceMaterial.Get() : DefaultMaterial.LoadSynchronous();
	if (!IsValid(MeshAsset) || !IsValid(BaseMaterial))
	{
		return;
	}
	const FLinearColor Colours[] = { FLinearColor(0.02f, 0.03f, 0.05f), FLinearColor(0.04f, 0.85f, 0.24f), FLinearColor::White };
	for (int32 Part = 0; Part < 3; ++Part)
	{
		auto* Stream = NewObject<UInstancedStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
		Streams.Add(Stream);
		Stream->SetupAttachment(this);
		Stream->SetMobility(EComponentMobility::Movable);
		Stream->SetStaticMesh(MeshAsset);
		Stream->SetVisibility(GetVisibleFlag());
		Stream->SetHiddenInGame(bHiddenInGame);
		Stream->SetCanEverAffectNavigation(false);
		Stream->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Stream->SetCollisionResponseToAllChannels(ECR_Ignore);
		Stream->SetGenerateOverlapEvents(false);
		Stream->SetCastShadow(false);
		Stream->SetRemoveSwap();
		Stream->SetNumCustomDataFloats(DreamWorldInstancesLocal::FloatCount);
		UMaterialInterface* DisplayMaterial = BaseMaterial;
		if (!InstanceMaterial)
		{
			UMaterialInstanceDynamic* Colour = UMaterialInstanceDynamic::Create(BaseMaterial, Stream);
			Colour->SetVectorParameterValue(TEXT("Color"), Colours[Part]);
			DisplayMaterial = Colour;
		}
		Stream->SetMaterial(0, DisplayMaterial);
		Stream->RegisterComponent();
	}

	Pending.Reset(Records.Num());
	for (auto& Pair : Records)
	{
		Pair.Value.Dirty = DreamWorldInstancesLocal::AllParts;
		Pending.Add(Pair.Key);
	}
}

void UDreamWorldInstancesComponent::ReleaseStreams()
{
	for (UInstancedStaticMeshComponent* Stream : Streams)
	{
		if (IsValid(Stream) && !Stream->IsBeingDestroyed() && !HasAnyFlags(RF_BeginDestroyed))
		{
			Stream->DestroyComponent();
		}
	}
	Streams.Reset();
	Pending.Reset();
	for (auto& Keys : KeysBySlot)
	{
		Keys.Reset();
	}
	for (auto& Pair : Records)
	{
		for (int32& Slot : Pair.Value.Slots)
		{
			Slot = INDEX_NONE;
		}
		Pair.Value.Dirty = 0;
	}
}

void UDreamWorldInstancesComponent::OnRegister()
{
	Super::OnRegister();
	Submit();
}

void UDreamWorldInstancesComponent::OnUnregister()
{
	ReleaseStreams();
	Super::OnUnregister();
}

void UDreamWorldInstancesComponent::OnVisibilityChanged()
{
	Super::OnVisibilityChanged();
	for (UInstancedStaticMeshComponent* Stream : Streams)
	{
		if (IsValid(Stream))
		{
			Stream->SetVisibility(GetVisibleFlag());
		}
	}
}

void UDreamWorldInstancesComponent::OnHiddenInGameChanged()
{
	Super::OnHiddenInGameChanged();
	for (UInstancedStaticMeshComponent* Stream : Streams)
	{
		if (IsValid(Stream))
		{
			Stream->SetHiddenInGame(bHiddenInGame);
		}
	}
}

void UDreamWorldInstancesComponent::SetAppearance(UStaticMesh* InMesh, UMaterialInterface* InMaterial)
{
	if (InstanceMesh == InMesh && InstanceMaterial == InMaterial)
	{
		return;
	}
	InstanceMesh = InMesh;
	InstanceMaterial = InMaterial;
	ReleaseStreams();
	Submit();
}

bool UDreamWorldInstancesComponent::QueueItem(const FDreamWorldBatchItem& Item)
{
	using namespace DreamWorldInstancesLocal;
	if ((Item.Shape != EDreamWorldBatchShape::Bar && Item.Shape != EDreamWorldBatchShape::Icon)
		|| Item.Size.ContainsNaN() || Item.Size.X <= 0.0 || Item.Size.Y <= 0.0
		|| !FMath::IsFinite(Item.Progress) || !Item.LocalTransform.IsValid() || Item.UVMin.ContainsNaN() || Item.UVMax.ContainsNaN())
	{
		return false;
	}
	FDreamWorldBatchItem Normalized = Item;
	Normalized.Progress = FMath::Clamp(Item.Progress, 0.0f, 1.0f);
	FRecord* Record = Records.Find(Item.Id);
	const uint8 Changed = Record ? ChangedParts(Record->Value, Normalized) : AllParts;
	if (Record == nullptr)
	{
		Record = &Records.Add(Item.Id);
	}
	if (Changed && !Record->Dirty)
	{
		Pending.Add(Item.Id);
	}
	Record->Dirty |= Changed;
	Record->Value = Normalized;
	return true;
}

bool UDreamWorldInstancesComponent::SetItem(const FDreamWorldBatchItem& Item)
{
	if (!QueueItem(Item))
	{
		return false;
	}
	Submit();
	return true;
}

int32 UDreamWorldInstancesComponent::SetItems(const TArray<FDreamWorldBatchItem>& InItems)
{
	int32 Count = 0;
	for (const auto& Item : InItems)
	{
		Count += QueueItem(Item) ? 1 : 0;
	}
	Submit();
	return Count;
}

bool UDreamWorldInstancesComponent::GetItem(int32 Id, FDreamWorldBatchItem& OutItem) const
{
	if (const FRecord* Record = Records.Find(Id))
	{
		OutItem = Record->Value;
		return true;
	}
	return false;
}

bool UDreamWorldInstancesComponent::SetProgress(int32 Id, float Progress)
{
	FDreamWorldBatchItem Item;
	if (!GetItem(Id, Item) || Item.Shape != EDreamWorldBatchShape::Bar)
	{
		return false;
	}
	Item.Progress = Progress;
	return SetItem(Item);
}

bool UDreamWorldInstancesComponent::SetItemTransform(int32 Id, const FTransform& LocalTransform)
{
	FDreamWorldBatchItem Item;
	if (!GetItem(Id, Item))
	{
		return false;
	}
	Item.LocalTransform = LocalTransform;
	return SetItem(Item);
}

void UDreamWorldInstancesComponent::RemoveSlot(FRecord& Record, int32 Part)
{
	int32& Index = Record.Slots[Part];
	if (Index != INDEX_NONE)
	{
		// The streams use SetRemoveSwap. Repair only the key that moved into the hole, independently
		// for each stream since a zero-progress item has no fill.
		Streams[Part]->RemoveInstance(Index);
		auto& Keys = KeysBySlot[Part];
		Keys.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		if (Keys.IsValidIndex(Index))
		{
			Records.FindChecked(Keys[Index]).Slots[Part] = Index;
		}
		Index = INDEX_NONE;
	}
}

bool UDreamWorldInstancesComponent::RemoveItem(int32 Id)
{
	FRecord* Record = Records.Find(Id);
	if (Record == nullptr)
	{
		return false;
	}
	for (int32 Part = 0; Part < Streams.Num(); ++Part)
	{
		RemoveSlot(*Record, Part);
	}
	if (Record->Dirty)
	{
		Pending.RemoveSingleSwap(Id, EAllowShrinking::No);
	}
	Records.Remove(Id);
	return true;
}

void UDreamWorldInstancesComponent::ClearItems()
{
	for (int32 Part = 0; Part < Streams.Num(); ++Part)
	{
		Streams[Part]->ClearInstances();
		KeysBySlot[Part].Reset();
	}
	Records.Reset();
	Pending.Reset();
}

void UDreamWorldInstancesComponent::Submit()
{
	using namespace DreamWorldInstancesLocal;
	CreateStreams();
	if (Pending.IsEmpty() || Streams.IsEmpty())
	{
		return;
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(DreamUI_WorldInstancesSubmit);
	TArray<FTransform> AddTransforms;
	TArray<int32> AddKeys;
	TArray<float> AddData;
	for (int32 Part = 0; Part < Streams.Num(); ++Part)
	{
		AddTransforms.Reset();
		AddKeys.Reset();
		AddData.Reset();
		UInstancedStaticMeshComponent* Stream = Streams[Part];
		for (int32 Id : Pending)
		{
			FRecord& Record = Records.FindChecked(Id);
			if (!(Record.Dirty & (1 << Part)))
			{
				continue;
			}
			if (!Wants(Record.Value, Part))
			{
				RemoveSlot(Record, Part);
				continue;
			}
			const FTransform Pose = InstanceTransform(Record.Value, Part);
			const int32 Index = Record.Slots[Part];
			if (Index == INDEX_NONE)
			{
				AddTransforms.Add(Pose);
				AddKeys.Add(Id);
				const int32 Offset = AddData.AddUninitialized(FloatCount);
				Pack(Record.Value, Part, AddData.GetData() + Offset);
			}
			else
			{
				// UE tracks these changes through its instance data manager for one end-of-frame upload.
				// Recreating the render state here would defeat the sparse update.
				float Data[FloatCount];
				Pack(Record.Value, Part, Data);
				Stream->UpdateInstanceTransform(Index, Pose, false, false, true);
				Stream->SetCustomData(Index, MakeArrayView(Data), false);
			}
			++Stats.InstanceWrites;
		}
		// Append only after all removals have settled the slots of surviving instances.
		if (!AddKeys.IsEmpty())
		{
			const int32 Start = Stream->GetInstanceCount();
			Stream->AddInstances(AddTransforms, false, false, false);
			Stream->SetCustomData(Start, Start + AddKeys.Num() - 1, AddData, false);
			for (int32 Id : AddKeys)
			{
				Records.FindChecked(Id).Slots[Part] = KeysBySlot[Part].Add(Id);
			}
			++Stats.BulkAdds;
		}
	}
	for (int32 Id : Pending)
	{
		Records.FindChecked(Id).Dirty = 0;
	}
	Pending.Reset();
}

const UInstancedStaticMeshComponent* UDreamWorldInstancesComponent::GetInstanceStream(EDreamWorldInstancePart Part) const
{
	const int32 Index = static_cast<int32>(Part);
	return Streams.IsValidIndex(Index) ? Streams[Index].Get() : nullptr;
}

int32 UDreamWorldInstancesComponent::FindInstanceIndex(int32 Id, EDreamWorldInstancePart Part) const
{
	const FRecord* Record = Records.Find(Id);
	const int32 Index = static_cast<int32>(Part);
	return Record && Streams.IsValidIndex(Index) ? Record->Slots[Index] : INDEX_NONE;
}

FDreamWorldInstanceStats UDreamWorldInstancesComponent::GetInstanceStats() const
{
	using namespace DreamWorldInstancesLocal;
	FDreamWorldInstanceStats Result = Stats;
	Result.ItemCount = Records.Num();
	Result.TrackInstances = KeysBySlot[Track].Num();
	Result.FillInstances = KeysBySlot[Fill].Num();
	Result.IconInstances = KeysBySlot[Icon].Num();
	return Result;
}
