// Copyright 2019-Present LexLiu. All Rights Reserved.

#include "Core/DreamUIRichTextImageData.h"
#include "Core/DreamUIWorldContext.h"
#include "Core/DreamUserWidget.h"

#include "Core/DreamUIManager.h"
#include "Extensions/UISpriteSequencePlayer.h"
#include "Utils/DreamUIUtils.h"
#include "Core/DreamUISpriteData_BaseObject.h"
#include "Core/Components/DreamWidget.h"
#include "Core/Components/DreamSprite.h"
#include "Engine/World.h"

#if WITH_EDITOR
void UDreamUIRichTextImageData::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	OnDataChange.Broadcast();
}
#endif

void UDreamUIRichTextImageData::SetImageMap(const TMap<FName, FDreamUIRichTextImageItemData>& value)
{
	ImageMap = value;
	OnDataChange.Broadcast();
}
void UDreamUIRichTextImageData::SetAnimationFps(float value)
{
	AnimationFps = value;
	OnDataChange.Broadcast();
}
void UDreamUIRichTextImageData::BroadcastOnDataChange()
{
	OnDataChange.Broadcast();
}

void UDreamUIRichTextImageData::CreateOrUpdateObject(UDreamWidget* parent, const TArray<FDreamUIText_RichTextImageTag>& imageTagData, TArray<TObjectPtr<UDreamWidget>>& CreatedImageObjectArray)
{
	//destroy extra
	while (CreatedImageObjectArray.Num() > imageTagData.Num())
	{
		auto lastIndex = CreatedImageObjectArray.Num() - 1;
		auto imageObj = CreatedImageObjectArray[lastIndex];
		if (IsValid(imageObj)) imageObj->DestroyWidget();
		CreatedImageObjectArray.RemoveAt(lastIndex);
	}
	CreatedImageObjectArray.SetNum(imageTagData.Num());
	for (int i = 0; i < imageTagData.Num(); i++)
	{
		const auto& Tag = imageTagData[i];
		const auto* Entry = ImageMap.Find(Tag.TagName);
		UClass* Class = Entry ? Entry->WidgetClass.Get() : nullptr;
		// A reading that contains another copy of its own label must not create children forever.
		if (Class && (Class->HasAnyClassFlags(CLASS_Abstract) || !parent->GetWorld())) Class = nullptr;
		for (auto* Ancestor = parent; Class && Ancestor; Ancestor = Ancestor->GetParent())
		{
			if (Ancestor->GetClass() == Class) Class = nullptr;
		}
		const FString Label = FString::Printf(TEXT("[%s]"), *Tag.TagName.ToString());
		auto* ImageWidget = CreatedImageObjectArray[i].Get();
		if (IsValid(ImageWidget) && (Class
			? ImageWidget->GetClass() != Class || ImageWidget->GetDisplayName() != Label
			: ImageWidget->IsA<UDreamUserWidget>() || !Cast<UDreamSprite>(ImageWidget->GetVisual())))
		{
			ImageWidget->DestroyWidget();
			ImageWidget = nullptr;
		}
		if (!IsValid(ImageWidget))
		{
			ImageWidget = Class ? CreateDreamWidget(parent->GetWorld(), Entry->WidgetClass, parent) : nullptr;
			if (!ImageWidget)
			{
				ImageWidget = NewObject<UDreamWidget>(parent->GetOuter());
				ImageWidget->SetParent(parent, false);
				ImageWidget->CreateNewVisual<UDreamSprite>();
			}
			ImageWidget->SetFlags(RF_Transient);
			CreatedImageObjectArray[i] = ImageWidget;
		}
		ImageWidget->SetDisplayName(Label);
		if (ImageWidget->IsA<UDreamUserWidget>())
		{
			ImageWidget->SetAnchorMin(parent->GetPivot());
			ImageWidget->SetAnchorMax(parent->GetPivot());
			ImageWidget->SetPivot(FVector2D(0.5, 0.5));
			ImageWidget->SetSizeDelta(Tag.Size);
			ImageWidget->SetAnchoredPosition(Tag.Position);
			continue;
		}
		auto* ImageVisual = CastChecked<UDreamSprite>(ImageWidget->GetVisual());
		if (auto imageItemPtr = ImageMap.Find(imageTagData[i].TagName))
		{
			auto& spriteFrames = imageItemPtr->Frames;
			auto SequencePlayerComp = ImageWidget->GetComponent<UUISpriteSequencePlayer>();
			if (spriteFrames.Num() == 0)
			{
				ImageVisual->SetSprite(nullptr, false);
				if (IsValid(SequencePlayerComp))
				{
					SequencePlayerComp->DestroyComponent();
				}
			}
			else if (spriteFrames.Num() == 1)
			{
				if (IsValid(SequencePlayerComp))
				{
					SequencePlayerComp->DestroyComponent();
				}
			}
			else
			{
				if (!IsValid(SequencePlayerComp))
				{
					SequencePlayerComp = ImageWidget->AddComponent<UUISpriteSequencePlayer>();
					SequencePlayerComp->SetSnapSpriteSize(false);
				}
				SequencePlayerComp->SetSpriteSequence(spriteFrames);
				SequencePlayerComp->SetFps(imageItemPtr->OverrideAnimationFps < 0 ? AnimationFps : imageItemPtr->OverrideAnimationFps);
				if (DreamUI::IsGameWorld(parent))
				{
					SequencePlayerComp->Play();
				}
			}
			ImageVisual->SetColor(imageTagData[i].TintColor);
			ImageWidget->SetAnchoredPosition(imageTagData[i].Position);
			ImageWidget->SetSizeDelta(imageTagData[i].Size);
		}
		else
		{
			ImageVisual->SetColor(imageTagData[i].TintColor);
			ImageWidget->SetAnchoredPosition(imageTagData[i].Position);
			ImageWidget->SetSizeDelta(FVector2D(imageTagData[i].Size));
		}
	}
}
bool UDreamUIRichTextImageData::GetImageSize(const FName& imageTag, FIntVector2& outSize)
{
	auto ImageItemData = ImageMap.Find(imageTag);
	if (!ImageItemData)return false;
	if (ImageItemData->WidgetClass)
	{
		outSize = FIntVector2(FMath::Max(1, ImageItemData->WidgetSize.X), FMath::Max(1, ImageItemData->WidgetSize.Y));
		return true;
	}
	if (ImageItemData->Frames.Num() == 0)
		return false;
	UDreamUISpriteData_BaseObject* sprite = ImageItemData->Frames[0].Get();
	if (!IsValid(sprite))
		return false;

	auto spriteWidth = sprite->GetSpriteInfo().Width;
	auto spriteHeight = sprite->GetSpriteInfo().Height;
	outSize = FIntVector2(spriteWidth, spriteHeight);
	return true;
}
