// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Core/DreamUIScriptPackages.h"
#include "Core/DreamUIWidgetRegistry.h"
#include "Animation/DreamUIMaterialSlots.h"
#include "Extensions/DreamCanvasRenderTargetPreviewer.h"
#include "Extensions/DreamPostProcessRenderElement.h"
#include "Extensions/DreamPostProcessRenderElement_Text.h"
#include "Extensions/DreamRetainerBox.h"
#include "Extensions/DreamStaticMesh.h"
#include "Modules/ModuleManager.h"

class FDreamGUIExtensionsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		// This module loads with the core, before anything compiles a .dui, so its types are there to be
		// found by a short name from the first compile on.
		DreamUI::RegisterRuntimeScriptPackage(TEXT("/Script/DreamGUIExtensions"));

		FDreamUIMaterialSlots::Register(UDreamStaticMesh::StaticClass(), TEXT("ReplaceMaterial"),
			NSLOCTEXT("DreamUIMaterialSlots", "StaticMeshReplaceMaterialSlot", "Replace Material"),
			[](UObject* InObject) -> UMaterialInterface*
			{
				// Uses the render material so a mesh default material can also be instanced and animated.
				return Cast<UDreamStaticMesh>(InObject) != nullptr ? Cast<UDreamStaticMesh>(InObject)->GetRenderMaterial() : nullptr;
			},
			[](UObject* InObject, UMaterialInterface* InMaterial)
			{
				if (UDreamStaticMesh* Mesh = Cast<UDreamStaticMesh>(InObject))
				{
					Mesh->SetReplaceMaterial(InMaterial);
				}
			},
			[](UObject* InObject)
			{
				return CastChecked<UDreamStaticMesh>(InObject)->GetReplaceMaterial() == nullptr;
			});

		FDreamUIMaterialSlots::Register(UDreamCanvasRenderTargetPreviewer::StaticClass(), TEXT("Material"),
			NSLOCTEXT("DreamUIMaterialSlots", "PreviewerMaterialSlot", "Material"),
			[](UObject* InObject) -> UMaterialInterface*
			{
				return Cast<UDreamCanvasRenderTargetPreviewer>(InObject) != nullptr ? Cast<UDreamCanvasRenderTargetPreviewer>(InObject)->GetPreviewMaterial() : nullptr;
			},
			[](UObject* InObject, UMaterialInterface* InMaterial)
			{
				if (UDreamCanvasRenderTargetPreviewer* Previewer = Cast<UDreamCanvasRenderTargetPreviewer>(InObject))
				{
					Previewer->SetPreviewMaterial(InMaterial);
				}
			});

		FDreamUIMaterialSlots::Register(UDreamPostProcessRenderElement::StaticClass(), TEXT("Material"),
			NSLOCTEXT("DreamUIMaterialSlots", "PostProcessMaterialSlot", "Material"),
			[](UObject* InObject) -> UMaterialInterface*
			{
				return Cast<UDreamPostProcessRenderElement>(InObject) != nullptr ? Cast<UDreamPostProcessRenderElement>(InObject)->GetMaterialInstanceForAnimation() : nullptr;
			},
			[](UObject* InObject, UMaterialInterface* InMaterial)
			{
				if (UDreamPostProcessRenderElement* Element = Cast<UDreamPostProcessRenderElement>(InObject))
				{
					Element->SetMaterialInstanceForAnimation(InMaterial);
				}
			});

		FDreamUIMaterialSlots::Register(UDreamPostProcessRenderElement_Text::StaticClass(), TEXT("OverrideMaterial"),
			NSLOCTEXT("DreamUIMaterialSlots", "PostProcessTextSlot", "Override Material"),
			[](UObject* InObject) -> UMaterialInterface*
			{
				return CastChecked<UDreamPostProcessRenderElement_Text>(InObject)->GetMaterialInstanceForAnimation();
			},
			[](UObject* InObject, UMaterialInterface* InMaterial)
			{
				CastChecked<UDreamPostProcessRenderElement_Text>(InObject)->SetMaterialInstanceForAnimation(InMaterial);
			});

		FDreamUIMaterialSlots::Register(UDreamRetainerBox::StaticClass(), TEXT("EffectMaterial"),
			NSLOCTEXT("DreamUIMaterialSlots", "RetainerBoxEffectMaterialSlot", "Effect Material"),
			[](UObject* InObject) -> UMaterialInterface*
			{
				return Cast<UDreamRetainerBox>(InObject) != nullptr ? Cast<UDreamRetainerBox>(InObject)->GetEffectMaterial() : nullptr;
			},
			[](UObject* InObject, UMaterialInterface* InMaterial)
			{
				if (UDreamRetainerBox* RetainerBox = Cast<UDreamRetainerBox>(InObject))
				{
					RetainerBox->SetEffectMaterial(InMaterial);
				}
			});
	}

	virtual void ShutdownModule() override
	{
		FDreamUIMaterialSlots::Unregister(UDreamStaticMesh::StaticClass());
		FDreamUIMaterialSlots::Unregister(UDreamCanvasRenderTargetPreviewer::StaticClass());
		FDreamUIMaterialSlots::Unregister(UDreamPostProcessRenderElement::StaticClass());
		FDreamUIMaterialSlots::Unregister(UDreamPostProcessRenderElement_Text::StaticClass());
		FDreamUIMaterialSlots::Unregister(UDreamRetainerBox::StaticClass());

		// The .dui tags this module declared call into its code.
		FDreamUIWidgetRegistry::UnregisterModule(TEXT("DreamGUIExtensions"));
		DreamUI::UnregisterRuntimeScriptPackage(TEXT("/Script/DreamGUIExtensions"));
	}
};

IMPLEMENT_MODULE(FDreamGUIExtensionsModule, DreamGUIExtensions)
