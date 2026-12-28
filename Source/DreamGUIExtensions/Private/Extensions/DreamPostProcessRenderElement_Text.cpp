// Copyright 2019-Present LexLiu. All Rights Reserved.


#include "Extensions/DreamPostProcessRenderElement_Text.h"

#include "Core/DreamUIGeometry.h"
#include "Core/DreamUIRuntimeObject.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamVisualPostProcess.h"
#include "Core/Components/DreamWidget.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Extensions/DreamPostProcessRenderElement.h"
#include "Core/DreamUIWidgetRegistry.h"

void UDreamPostProcessRenderElement_Text::BeginPlay()
{
	Super::BeginPlay();
	RegisterPostProcessChangedEvent();
}

void UDreamPostProcessRenderElement_Text::EndPlay()
{
	Super::EndPlay();
	UnregisterPostProcessChangedEvent();
}

#if WITH_EDITOR
void UDreamPostProcessRenderElement_Text::PreEditChange(FProperty* PropertyAboutToChange)
{
	Super::PreEditChange(PropertyAboutToChange);
	// Null means "an undo is about to restore everything", which no per-property branch below can
	// answer. See the note on UDreamWidget::PreEditChange.
	if (PropertyAboutToChange == nullptr)
	{
		return;
	}
	auto PropName = PropertyAboutToChange->GetFName();
	if (PropName == GET_MEMBER_NAME_CHECKED(UDreamPostProcessRenderElement_Text, PostProcess))
	{
		UnregisterPostProcessChangedEvent();
	}
}
void UDreamPostProcessRenderElement_Text::PostEditChangeProperty(struct FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	if (auto Property = PropertyChangedEvent.Property)
	{
		auto PropName = Property->GetFName();
		if (PropName == GET_MEMBER_NAME_CHECKED(UDreamPostProcessRenderElement_Text, PostProcess))
		{
			RegisterPostProcessChangedEvent();
			MaterialInstanceDynamic = nullptr;
			MarkMaterialDirty();
			MarkTextureDirty();
		}
		else if (PropName == GET_MEMBER_NAME_CHECKED(UDreamPostProcessRenderElement_Text, OverrideMaterial))
		{
			MaterialInstanceDynamic = nullptr;
			MarkMaterialDirty();
		}
	}
}
#endif

void UDreamPostProcessRenderElement_Text::RegisterPostProcessChangedEvent()
{
	if (bHasRegisterPostProcessChangedEvent)return;
	// Asked for once and checked, the way Unregister below has checked it since someone crashed on
	// it: a post-process that is valid as a component can still have no owning widget.
	UDreamWidget* PostProcessWidget = PostProcess.IsValid() ? PostProcess->GetWidget() : nullptr;
	if (PostProcessWidget != nullptr)
	{
		bHasRegisterPostProcessChangedEvent = true;
		PostProcessWidget->GetDimensionChangedEvent().AddWeakLambda(this, [=, this](bool, bool, bool)
		{
			MarkCanvasUpdate();
		});
		PostProcessWidget->GetTransformChangedEvent().AddWeakLambda(this, [=, this]()
		{
			MarkCanvasUpdate();
		});
		PostProcess->GetRenderTargetChangedEvent().AddWeakLambda(this, [this](UTextureRenderTarget2D* Target)
		{
			// Setting a null texture on a MID leaves the previous override in place. Drop this visual's
			// instance so that the next material starts from the author's defaults.
			if (!Target)
			{
				MaterialInstanceDynamic = nullptr;
			}
			MarkTextureDirty();
			MarkMaterialDirty();
		});
	}
}

void UDreamPostProcessRenderElement_Text::UnregisterPostProcessChangedEvent()
{
	if (!bHasRegisterPostProcessChangedEvent)return;
	bHasRegisterPostProcessChangedEvent = false;
	if (PostProcess.IsValid() && PostProcess->GetWidget())
	{
		PostProcess->GetWidget()->GetDimensionChangedEvent().RemoveAll(this);
		PostProcess->GetWidget()->GetTransformChangedEvent().RemoveAll(this);
		PostProcess->GetRenderTargetChangedEvent().RemoveAll(this);
	}
}

void UDreamPostProcessRenderElement_Text::SetMaterialParameter()
{
	UDreamVisualPostProcess* Source = PostProcess.Get();
	UTextureRenderTarget2D* Target = Source ? Source->GetOutputRenderTarget() : nullptr;
	if (Target)
	{
		CheckMaterialInstanceDynamic();
		if (IsValid(MaterialInstanceDynamic))
		{
			MaterialInstanceDynamic->SetTextureParameterValue(DreamUI_PostProcessTexture, Target);
			UDreamPostProcessRenderElement::SetMaterialMatrixProperty(Source, MaterialInstanceDynamic);
		}
	}
}

void UDreamPostProcessRenderElement_Text::CheckMaterialInstanceDynamic()
{
	// Made from the override material, and made again when that is another one: SetOverrideMaterial marks the
	// material dirty and nothing more, so the instance kept from the material before went on drawing it. With no
	// override material there is nothing to instance, and the old instance is let go too.
	if (IsValid(MaterialInstanceDynamic) && MaterialInstanceDynamic->Parent != OverrideMaterial)
	{
		MaterialInstanceDynamic = nullptr;
	}
	if (!IsValid(MaterialInstanceDynamic))
	{
		if (IsValid(OverrideMaterial))
		{
			MaterialInstanceDynamic = UMaterialInstanceDynamic::Create(OverrideMaterial, this);
			MaterialInstanceDynamic->SetFlags(DreamUI::RuntimeObjectFlags);
		}
	}
}

FName UDreamPostProcessRenderElement_Text::DreamUI_PostProcessTexture = FName(TEXT("DreamUI_PostProcessTexture"));
UMaterialInterface* UDreamPostProcessRenderElement_Text::GetMaterialToCreateGeometry()
{
	CheckMaterialInstanceDynamic();
	return MaterialInstanceDynamic;
}

void UDreamPostProcessRenderElement_Text::OnBeforeCreateOrUpdateGeometry()
{
	Super::OnBeforeCreateOrUpdateGeometry();
	RegisterPostProcessChangedEvent();
	SetMaterialParameter();//this will set parameter no mater geometry changes
}

DECLARE_DREAM_GUI_VISUAL("PostProcessRenderElementText", UDreamPostProcessRenderElement_Text)
