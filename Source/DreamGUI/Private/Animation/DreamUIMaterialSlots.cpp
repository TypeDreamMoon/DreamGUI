// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Animation/DreamUIMaterialSlots.h"

#include "Core/DreamUIImageBrush.h"
#include "Core/Components/DreamImage.h"
#include "Core/Components/DreamSpriteBase.h"
#include "Core/Components/DreamText.h"
#include "Core/Components/DreamTextureBase.h"
#include "Materials/MaterialInterface.h"

namespace DreamUIMaterialSlotsLocal
{
	struct FSlotEntry
	{
		UClass* OwnerClass = nullptr;
		FName SlotId = NAME_None;
		FText DisplayName;
		FDreamUIMaterialSlots::FGetMaterialFn Getter;
		FDreamUIMaterialSlots::FSetMaterialFn Setter;
		FDreamUIMaterialSlots::FIsInheritedFn IsInherited;
	};

	TArray<FSlotEntry>& Entries()
	{
		static TArray<FSlotEntry> Instance;
		return Instance;
	}

	const FSlotEntry* FindEntry(UObject* InObject, FName InSlotId)
	{
		if (InObject == nullptr || InSlotId == NAME_None)
		{
			return nullptr;
		}
		const TArray<FSlotEntry>& All = Entries();
		// Walk from the most-derived class upwards so a subclass can override a base slot's accessor.
		for (UClass* Class = InObject->GetClass(); Class != nullptr; Class = Class->GetSuperClass())
		{
			for (int32 Index = All.Num() - 1; Index >= 0; --Index)
			{
				const FSlotEntry& Entry = All[Index];
				if (Entry.OwnerClass == Class && Entry.SlotId == InSlotId)
				{
					return &Entry;
				}
			}
		}
		return nullptr;
	}

	void EnsureBuiltInSlotsRegistered()
	{
		static bool bRegistered = false;
		if (bRegistered)
		{
			return;
		}
		// Set before registering so the public Register entry point can re-enter safely.
		bRegistered = true;

		FDreamUIMaterialSlots::Register(UDreamImage::StaticClass(), TEXT("Brush.ResourceObject"),
			NSLOCTEXT("DreamUIMaterialSlots", "ImageBrushSlot", "Image (Brush)"),
			[](UObject* InObject) -> UMaterialInterface*
			{
				if (const UDreamImage* Image = Cast<UDreamImage>(InObject))
				{
					return Cast<UMaterialInterface>(Image->GetBrush().GetResourceObject());
				}
				return nullptr;
			},
			[](UObject* InObject, UMaterialInterface* InMaterial)
			{
				if (UDreamImage* Image = Cast<UDreamImage>(InObject))
				{
					FDreamUIImageBrush Brush = Image->GetBrush();
					if (Brush.GetResourceObject() != InMaterial)
					{
						Brush.SetResourceObject(InMaterial);
						Image->SetBrush(Brush);
					}
				}
			});

		FDreamUIMaterialSlots::Register(UDreamText::StaticClass(), TEXT("OverrideMaterial"),
			NSLOCTEXT("DreamUIMaterialSlots", "TextOverrideMaterialSlot", "Override Material"),
			[](UObject* InObject) -> UMaterialInterface*
			{
				return Cast<UDreamText>(InObject) != nullptr ? Cast<UDreamText>(InObject)->GetOverrideMaterial() : nullptr;
			},
			[](UObject* InObject, UMaterialInterface* InMaterial)
			{
				if (UDreamText* Text = Cast<UDreamText>(InObject))
				{
					Text->SetOverrideMaterial(InMaterial);
				}
			});

		FDreamUIMaterialSlots::Register(UDreamTextureBase::StaticClass(), TEXT("OverrideMaterial"),
			NSLOCTEXT("DreamUIMaterialSlots", "TextureOverrideMaterialSlot", "Override Material"),
			[](UObject* InObject) -> UMaterialInterface*
			{
				return Cast<UDreamTextureBase>(InObject) != nullptr ? Cast<UDreamTextureBase>(InObject)->GetOverrideMaterial() : nullptr;
			},
			[](UObject* InObject, UMaterialInterface* InMaterial)
			{
				if (UDreamTextureBase* Texture = Cast<UDreamTextureBase>(InObject))
				{
					Texture->SetOverrideMaterial(InMaterial);
				}
			});

		FDreamUIMaterialSlots::Register(UDreamSpriteBase::StaticClass(), TEXT("OverrideMaterial"),
			NSLOCTEXT("DreamUIMaterialSlots", "SpriteOverrideMaterialSlot", "Override Material"),
			[](UObject* InObject) -> UMaterialInterface*
			{
				return Cast<UDreamSpriteBase>(InObject) != nullptr ? Cast<UDreamSpriteBase>(InObject)->GetOverrideMaterial() : nullptr;
			},
			[](UObject* InObject, UMaterialInterface* InMaterial)
			{
				if (UDreamSpriteBase* Sprite = Cast<UDreamSpriteBase>(InObject))
				{
					Sprite->SetOverrideMaterial(InMaterial);
				}
			});
	}
}

void FDreamUIMaterialSlots::Register(UClass* InClass, FName InSlotId, const FText& InDisplayName,
	FGetMaterialFn InGetter, FSetMaterialFn InSetter, FIsInheritedFn InIsInherited)
{
	DreamUIMaterialSlotsLocal::EnsureBuiltInSlotsRegistered();
	if (InClass == nullptr || InSlotId == NAME_None || !InGetter || !InSetter)
	{
		return;
	}

	TArray<DreamUIMaterialSlotsLocal::FSlotEntry>& All = DreamUIMaterialSlotsLocal::Entries();
	for (DreamUIMaterialSlotsLocal::FSlotEntry& Entry : All)
	{
		if (Entry.OwnerClass == InClass && Entry.SlotId == InSlotId)
		{
			Entry.DisplayName = InDisplayName;
			Entry.Getter = MoveTemp(InGetter);
			Entry.Setter = MoveTemp(InSetter);
			Entry.IsInherited = MoveTemp(InIsInherited);
			return;
		}
	}

	DreamUIMaterialSlotsLocal::FSlotEntry NewEntry;
	NewEntry.OwnerClass = InClass;
	NewEntry.SlotId = InSlotId;
	NewEntry.DisplayName = InDisplayName;
	NewEntry.Getter = MoveTemp(InGetter);
	NewEntry.Setter = MoveTemp(InSetter);
	NewEntry.IsInherited = MoveTemp(InIsInherited);
	All.Add(MoveTemp(NewEntry));
}

void FDreamUIMaterialSlots::Unregister(UClass* InClass)
{
	if (InClass == nullptr)
	{
		return;
	}
	TArray<DreamUIMaterialSlotsLocal::FSlotEntry>& All = DreamUIMaterialSlotsLocal::Entries();
	All.RemoveAll([InClass](const DreamUIMaterialSlotsLocal::FSlotEntry& Entry)
	{
		return Entry.OwnerClass == InClass;
	});
}

bool FDreamUIMaterialSlots::HasSlot(UObject* InObject, FName InSlotId)
{
	DreamUIMaterialSlotsLocal::EnsureBuiltInSlotsRegistered();
	return DreamUIMaterialSlotsLocal::FindEntry(InObject, InSlotId) != nullptr;
}

bool FDreamUIMaterialSlots::IsInherited(UObject* InObject, FName InSlotId)
{
	DreamUIMaterialSlotsLocal::EnsureBuiltInSlotsRegistered();
	const auto* Entry = DreamUIMaterialSlotsLocal::FindEntry(InObject, InSlotId);
	return Entry != nullptr && Entry->IsInherited && Entry->IsInherited(InObject);
}

UMaterialInterface* FDreamUIMaterialSlots::GetMaterial(UObject* InObject, FName InSlotId)
{
	DreamUIMaterialSlotsLocal::EnsureBuiltInSlotsRegistered();
	const DreamUIMaterialSlotsLocal::FSlotEntry* Entry = DreamUIMaterialSlotsLocal::FindEntry(InObject, InSlotId);
	return Entry != nullptr ? Entry->Getter(InObject) : nullptr;
}

void FDreamUIMaterialSlots::SetMaterial(UObject* InObject, FName InSlotId, UMaterialInterface* InMaterial)
{
	DreamUIMaterialSlotsLocal::EnsureBuiltInSlotsRegistered();
	const DreamUIMaterialSlotsLocal::FSlotEntry* Entry = DreamUIMaterialSlotsLocal::FindEntry(InObject, InSlotId);
	if (Entry != nullptr)
	{
		Entry->Setter(InObject, InMaterial);
	}
}

void FDreamUIMaterialSlots::GetSlots(UObject* InObject, TArray<FDreamUIMaterialSlotInfo>& OutSlots)
{
	DreamUIMaterialSlotsLocal::EnsureBuiltInSlotsRegistered();
	if (!IsValid(InObject))
	{
		return;
	}

	const TArray<DreamUIMaterialSlotsLocal::FSlotEntry>& All = DreamUIMaterialSlotsLocal::Entries();
	for (const DreamUIMaterialSlotsLocal::FSlotEntry& Entry : All)
	{
		if (InObject->IsA(Entry.OwnerClass) && DreamUIMaterialSlotsLocal::FindEntry(InObject, Entry.SlotId) == &Entry)
		{
			bool bAlreadyListed = false;
			for (const FDreamUIMaterialSlotInfo& Listed : OutSlots)
			{
				if (Listed.SlotId == Entry.SlotId)
				{
					bAlreadyListed = true;
					break;
				}
			}
			if (!bAlreadyListed)
			{
				FDreamUIMaterialSlotInfo Info;
				Info.SlotId = Entry.SlotId;
				Info.DisplayName = Entry.DisplayName;
				OutSlots.Add(Info);
			}
		}
	}
}
