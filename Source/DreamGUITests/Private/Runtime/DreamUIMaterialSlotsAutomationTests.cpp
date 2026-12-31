// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Animation/DreamUIMaterialSlots.h"
#include "Animation/DreamWidgetAnimation.h"
#include "Animation/MovieSceneDreamUIComponentTypes.h"
#include "Animation/MovieSceneDreamUIMaterialSystem.h"
#include "Animation/MovieSceneDreamUIMaterialTrack.h"
#include "Core/Components/DreamImage.h"
#include "Core/Components/DreamSprite.h"
#include "Core/Components/DreamText.h"
#include "Core/Components/DreamTexture.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIBehaviour.h"
#include "Core/DreamUIImageBrush.h"
#include "Core/DreamUIRuntimeObject.h"
#include "Core/DreamWidgetTree.h"
#include "Extensions/DreamCanvasRenderTargetPreviewer.h"
#include "Extensions/DreamPostProcessRenderElement.h"
#include "Extensions/DreamRetainerBox.h"
#include "Extensions/DreamStaticMesh.h"
#include "Materials/Material.h"
#include "DreamMaterialTestHelpers.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MovieScene.h"
#include "Sections/MovieSceneParameterSection.h"
#include "UObject/GarbageCollection.h"
#include "UObject/StrongObjectPtr.h"

namespace DreamUIMaterialSlotsTestLocal
{
	/** A visual placed on a real widget in a UDreamWidgetTree, with no canvas or RHI needed. */
	struct FSlotVisualFixture
	{
		TStrongObjectPtr<UDreamWidgetTree> Tree;
		UDreamWidget* Widget = nullptr;

		explicit FSlotVisualFixture(UClass* InVisualClass)
		{
			Tree.Reset(NewObject<UDreamWidgetTree>(GetTransientPackage()));
			Widget = Tree->ConstructWidget(UDreamWidget::StaticClass(), FName(TEXT("MaterialSlotHost")));
			if (Widget != nullptr)
			{
				Tree->RootWidget = Widget;
				Widget->CreateNewVisual(InVisualClass);
			}
		}

		~FSlotVisualFixture()
		{
			if (IsValid(Widget))
			{
				Widget->DestroyWidget();
				Widget = nullptr;
			}
		}

		UDreamVisual* Visual() const { return IsValid(Widget) ? Widget->GetVisual() : nullptr; }
	};

	bool HasSlotInfo(const TArray<FDreamUIMaterialSlotInfo>& Slots, FName SlotId)
	{
		for (const FDreamUIMaterialSlotInfo& Info : Slots)
		{
			if (Info.SlotId == SlotId)
			{
				return true;
			}
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamUIMaterialSlotsCoreSlotsTest,
	"DreamGUI.Animation.MaterialSlots.CoreVisualSlotsReadAndWriteMaterials",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamUIMaterialSlotsCoreSlotsTest::RunTest(const FString& Parameters)
{
	using namespace DreamUIMaterialSlotsTestLocal;

	TStrongObjectPtr<UMaterial> MatAObj(MakeScalarMaterial(TEXT("SlotGlow")));
	TStrongObjectPtr<UMaterial> MatBObj(MakeScalarMaterial(TEXT("SlotTint")));
	UMaterialInterface* MatA = MatAObj.Get();
	UMaterialInterface* MatB = MatBObj.Get();

	// Image: Brush.ResourceObject, and not TextureBase's OverrideMaterial.
	FSlotVisualFixture ImageFixture(UDreamImage::StaticClass());
	UDreamImage* Image = Cast<UDreamImage>(ImageFixture.Visual());
	if (!TestNotNull(TEXT("Image visual created"), Image)) return false;
	TestTrue(TEXT("Image exposes Brush.ResourceObject"),
		FDreamUIMaterialSlots::HasSlot(Image, TEXT("Brush.ResourceObject")));
	TestFalse(TEXT("Image does not expose OverrideMaterial (its brush is what draws it)"),
		FDreamUIMaterialSlots::HasSlot(Image, TEXT("OverrideMaterial")));

	TArray<FDreamUIMaterialSlotInfo> ImageSlots;
	FDreamUIMaterialSlots::GetSlots(Image, ImageSlots);
	TestEqual(TEXT("Image lists exactly one slot"), ImageSlots.Num(), 1);
	TestTrue(TEXT("Image slot id is Brush.ResourceObject"), HasSlotInfo(ImageSlots, TEXT("Brush.ResourceObject")));

	FDreamUIMaterialSlots::SetMaterial(Image, TEXT("Brush.ResourceObject"), MatA);
	TestEqual(TEXT("Image brush resource receives the material"),
		Cast<UMaterialInterface>(Image->GetBrush().GetResourceObject()), MatA);
	TestEqual(TEXT("Slot getter agrees with brush"),
		FDreamUIMaterialSlots::GetMaterial(Image, TEXT("Brush.ResourceObject")), MatA);
	FDreamUIMaterialSlots::SetMaterial(Image, TEXT("Brush.ResourceObject"), MatB);
	TestEqual(TEXT("Writing a second material replaces the first in the brush"),
		FDreamUIMaterialSlots::GetMaterial(Image, TEXT("Brush.ResourceObject")), MatB);

	// Text, Texture and Sprite all draw OverrideMaterial through the OverrideMaterial slot.
	struct FOverrideCase
	{
		UClass* VisualClass;
		const TCHAR* Label;
	};
	const FOverrideCase Cases[] = {
		{ UDreamText::StaticClass(), TEXT("Text") },
		{ UDreamTexture::StaticClass(), TEXT("Texture") },
		{ UDreamSprite::StaticClass(), TEXT("Sprite") },
	};
	for (const FOverrideCase& Case : Cases)
	{
		FSlotVisualFixture Fixture(Case.VisualClass);
		UDreamVisual* Visual = Fixture.Visual();
		if (!TestNotNull(Case.Label, Visual)) return false;
		TestTrue(*FString::Printf(TEXT("%s exposes OverrideMaterial"), Case.Label),
			FDreamUIMaterialSlots::HasSlot(Visual, TEXT("OverrideMaterial")));
		FDreamUIMaterialSlots::SetMaterial(Visual, TEXT("OverrideMaterial"), MatA);
		TestEqual(*FString::Printf(TEXT("%s stores the override material"), Case.Label),
			FDreamUIMaterialSlots::GetMaterial(Visual, TEXT("OverrideMaterial")), MatA);
		FDreamUIMaterialSlots::SetMaterial(Visual, TEXT("OverrideMaterial"), nullptr);
		TestNull(*FString::Printf(TEXT("%s override material clears to null"), Case.Label),
			FDreamUIMaterialSlots::GetMaterial(Visual, TEXT("OverrideMaterial")));
	}

	// Unregistered slot ids are ignored rather than crashing or touching other slots.
	TestNull(TEXT("Unknown slot reads null"), FDreamUIMaterialSlots::GetMaterial(Image, TEXT("NoSuchSlot")));
	FDreamUIMaterialSlots::SetMaterial(Image, TEXT("NoSuchSlot"), MatA);
	TestEqual(TEXT("Unknown slot write does not touch the brush slot"),
		FDreamUIMaterialSlots::GetMaterial(Image, TEXT("Brush.ResourceObject")), MatB);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamUIMaterialSlotsExtensionSlotsTest,
	"DreamGUI.Animation.MaterialSlots.ExtensionSlotsRouteToTheirRenderedMaterials",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamUIMaterialSlotsExtensionSlotsTest::RunTest(const FString& Parameters)
{
	using namespace DreamUIMaterialSlotsTestLocal;

	TStrongObjectPtr<UMaterial> MatAObj(MakeScalarMaterial(TEXT("SlotGlow")));
	UMaterialInterface* MatA = MatAObj.Get();

	// StaticMesh is a UDreamVisualDirectMesh, not a UDreamVisualBatchMesh: the old accessor cast failed here.
	FSlotVisualFixture MeshFixture(UDreamStaticMesh::StaticClass());
	UDreamStaticMesh* Mesh = Cast<UDreamStaticMesh>(MeshFixture.Visual());
	if (!TestNotNull(TEXT("StaticMesh visual created"), Mesh)) return false;
	TestTrue(TEXT("StaticMesh exposes ReplaceMaterial"),
		FDreamUIMaterialSlots::HasSlot(Mesh, TEXT("ReplaceMaterial")));
	FDreamUIMaterialSlots::SetMaterial(Mesh, TEXT("ReplaceMaterial"), MatA);
	TestEqual(TEXT("StaticMesh ReplaceMaterial setter and render getter agree"),
		FDreamUIMaterialSlots::GetMaterial(Mesh, TEXT("ReplaceMaterial")), MatA);

	FSlotVisualFixture PreviewerFixture(UDreamCanvasRenderTargetPreviewer::StaticClass());
	UDreamCanvasRenderTargetPreviewer* Previewer = Cast<UDreamCanvasRenderTargetPreviewer>(PreviewerFixture.Visual());
	if (!TestNotNull(TEXT("Previewer visual created"), Previewer)) return false;
	TestTrue(TEXT("Previewer exposes Material"),
		FDreamUIMaterialSlots::HasSlot(Previewer, TEXT("Material")));
	FDreamUIMaterialSlots::SetMaterial(Previewer, TEXT("Material"), MatA);
	TestEqual(TEXT("Previewer GetPreviewMaterial returns what was set"),
		static_cast<UMaterialInterface*>(Previewer->GetPreviewMaterial()), MatA);

	// RetainerBox is a Behaviour on a widget rather than its Visual; it renders EffectMaterial through DisplayVisual.
	FSlotVisualFixture RetainerHostFixture(UDreamImage::StaticClass());
	UDreamRetainerBox* Retainer = RetainerHostFixture.Widget != nullptr
		? RetainerHostFixture.Widget->AddComponent<UDreamRetainerBox>() : nullptr;
	if (!TestNotNull(TEXT("RetainerBox behaviour added"), Retainer)) return false;
	TestTrue(TEXT("RetainerBox exposes EffectMaterial"),
		FDreamUIMaterialSlots::HasSlot(Retainer, TEXT("EffectMaterial")));
	FDreamUIMaterialSlots::SetMaterial(Retainer, TEXT("EffectMaterial"), MatA);
	TestEqual(TEXT("RetainerBox GetEffectMaterial returns what was set"),
		static_cast<UMaterialInterface*>(Retainer->GetEffectMaterial()), MatA);

	// PostProcessRenderElement keeps its own MaterialInstanceDynamic; a base material gets an instance for it.
	FSlotVisualFixture PostProcessFixture(UDreamPostProcessRenderElement::StaticClass());
	UDreamPostProcessRenderElement* PostProcess = Cast<UDreamPostProcessRenderElement>(PostProcessFixture.Visual());
	if (!TestNotNull(TEXT("PostProcessRenderElement visual created"), PostProcess)) return false;
	FDreamUIMaterialSlots::SetMaterial(PostProcess, TEXT("Material"), MatA);
	UMaterialInstanceDynamic* PostMID = Cast<UMaterialInstanceDynamic>(
		FDreamUIMaterialSlots::GetMaterial(PostProcess, TEXT("Material")));
	if (TestNotNull(TEXT("PostProcess slot answers with a MID"), PostMID))
	{
		TestEqual(TEXT("PostProcess MID is parented to the material that was assigned"), PostMID->Parent.Get(), MatA);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamUIMaterialCollectedBindingTest,
	"DreamGUI.Animation.MaterialSlots.ACollectedBindingCannotBeRestored",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamUIMaterialCollectedBindingTest::RunTest(const FString& Parameters)
{
	using namespace DreamUIMaterialSlotsTestLocal;
	UE::MovieScene::FDreamUIMaterialKey Key;
	{
		FSlotVisualFixture Fixture(UDreamImage::StaticClass());
		if (!TestNotNull(TEXT("the source visual"), Fixture.Visual())) return false;
		Key.Object = FObjectKey(Fixture.Visual());
		Key.MaterialHandle = FDreamUIMaterialHandle(TEXT("Brush.ResourceObject"));
	}
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, /*bPerformFullPurge*/ true);
	TestNull(TEXT("the source was collected"), Key.Object.ResolveObjectPtr());
	const UE::MovieScene::FDreamUIMaterialAccessor Accessor(Key);
	TestFalse(TEXT("there is no target to restore"), static_cast<bool>(Accessor));
	TestNull(TEXT("the collected slot cannot be read"), Accessor.GetMaterial());
	Accessor.SetMaterial(nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamUIMaterialAccessorMIDAndRestoreTest,
	"DreamGUI.Animation.MaterialSlots.AccessorCreatesMIDOnAnySlotOwnerAndRestoresIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamUIMaterialAccessorMIDAndRestoreTest::RunTest(const FString& Parameters)
{
	using namespace DreamUIMaterialSlotsTestLocal;

	TStrongObjectPtr<UMaterial> BaseMatObj(MakeScalarMaterial(TEXT("SlotGlow")));
	UMaterialInterface* BaseMat = BaseMatObj.Get();

	// Image brush path.
	FSlotVisualFixture ImageFixture(UDreamImage::StaticClass());
	UDreamImage* Image = Cast<UDreamImage>(ImageFixture.Visual());
	if (!TestNotNull(TEXT("Image visual created"), Image)) return false;
	FDreamUIMaterialSlots::SetMaterial(Image, TEXT("Brush.ResourceObject"), BaseMat);

	const FDreamUIMaterialHandle ImageHandle(TEXT("Brush.ResourceObject"));
	UE::MovieScene::FDreamUIMaterialAccessor ImageAccessor(Image, ImageHandle);
	TestTrue(TEXT("Accessor for a live slot is valid"), static_cast<bool>(ImageAccessor));
	TestEqual(TEXT("Accessor reads the source material"), ImageAccessor.GetMaterial(), BaseMat);

	UMaterialInstanceDynamic* MID = ImageAccessor.CreateDynamicMaterial(BaseMat);
	if (TestNotNull(TEXT("Accessor creates a MID"), MID))
	{
		TestEqual(TEXT("MID parent is the source material"), MID->Parent.Get(), BaseMat);
		TestEqual(TEXT("MID is assigned into the Image brush"), ImageAccessor.GetMaterial(), static_cast<UMaterialInterface*>(MID));
		TestTrue(TEXT("MID carries runtime flags so it is not saved into the asset"),
			MID->HasAllFlags(DreamUI::RuntimeObjectFlags));
	}
	ImageAccessor.SetMaterial(BaseMat);
	TestEqual(TEXT("Restoring pre-animated material puts the source material back"),
		FDreamUIMaterialSlots::GetMaterial(Image, TEXT("Brush.ResourceObject")), BaseMat);

	// Behaviour owner (RetainerBox EffectMaterial): owner is not even a UDreamVisual.
	FSlotVisualFixture RetainerHost(UDreamImage::StaticClass());
	UDreamRetainerBox* Retainer = RetainerHost.Widget != nullptr
		? RetainerHost.Widget->AddComponent<UDreamRetainerBox>() : nullptr;
	if (!TestNotNull(TEXT("Retainer behaviour created"), Retainer)) return false;
	FDreamUIMaterialSlots::SetMaterial(Retainer, TEXT("EffectMaterial"), BaseMat);
	UE::MovieScene::FDreamUIMaterialAccessor RetainerAccessor(
		Retainer, FDreamUIMaterialHandle(TEXT("EffectMaterial")));
	TestTrue(TEXT("Behaviour-owned slot is valid in the accessor"), static_cast<bool>(RetainerAccessor));
	UMaterialInstanceDynamic* RetainerMID = RetainerAccessor.CreateDynamicMaterial(BaseMat);
	TestNotNull(TEXT("Behaviour-owned slot creates a MID"), RetainerMID);
	TestEqual(TEXT("Retainer renders with the MID after creation"),
		static_cast<UMaterialInterface*>(Retainer->GetEffectMaterial()), static_cast<UMaterialInterface*>(RetainerMID));
	RetainerAccessor.SetMaterial(BaseMat);
	TestEqual(TEXT("Retainer restores its original effect material"),
		static_cast<UMaterialInterface*>(Retainer->GetEffectMaterial()), BaseMat);

	// Slot path component and handle identity.
	TestEqual(TEXT("Material path stores the slot id"),
		UE::MovieScene::FDreamUIMaterialPath(TEXT("Brush.ResourceObject")).SlotId, FName(TEXT("Brush.ResourceObject")));
	TestTrue(TEXT("The same slot yields equal handles"),
		ImageHandle == FDreamUIMaterialHandle(TEXT("Brush.ResourceObject")));
	TestTrue(TEXT("Different slot is a different handle"),
		ImageHandle != FDreamUIMaterialHandle(TEXT("OtherSlot")));

	// Invalid slot makes the accessor refuse cleanly.
	UE::MovieScene::FDreamUIMaterialAccessor BadAccessor(
		Image, FDreamUIMaterialHandle(TEXT("MissingSlot")));
	TestFalse(TEXT("Unknown slot yields an unusable accessor"), static_cast<bool>(BadAccessor));
	TestNull(TEXT("Unusable accessor reads null"), BadAccessor.GetMaterial());
	BadAccessor.SetMaterial(BaseMat);
	TestEqual(TEXT("Unusable accessor leaves the real brush untouched"),
		FDreamUIMaterialSlots::GetMaterial(Image, TEXT("Brush.ResourceObject")), BaseMat);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamUIMaterialTrackSlotIdSupportTest,
	"DreamGUI.Animation.MaterialSlots.MaterialTrackUsesSlotIdsAndIsSupported",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamUIMaterialTrackSlotIdSupportTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UDreamWidgetAnimation> Animation(NewObject<UDreamWidgetAnimation>(GetTransientPackage()));
	if (!TestNotNull(TEXT("Animation has a MovieScene"), Animation->GetMovieScene())) return false;

	TestTrue(TEXT("DreamUI animations support material tracks"),
		Animation->IsTrackSupported(UMovieSceneDreamUIMaterialTrack::StaticClass()) == ETrackSupport::Supported);

	UMovieSceneDreamUIMaterialTrack* LegacyTrack = NewObject<UMovieSceneDreamUIMaterialTrack>();
	LegacyTrack->SetPropertyName(TEXT("ResourceObject"));
	TestEqual(TEXT("Legacy ResourceObject property name normalizes to the brush slot id"),
		LegacyTrack->GetPropertyName(), FName(TEXT("Brush.ResourceObject")));
	TestEqual(TEXT("Track name follows the slot id"),
		LegacyTrack->GetTrackName(), FName(TEXT("Brush.ResourceObject")));
	TestTrue(TEXT("Material track supports parameter sections"),
		LegacyTrack->SupportsType(UMovieSceneParameterSection::StaticClass()));

	LegacyTrack->SetPropertyName(TEXT("EffectMaterial"));
	TestEqual(TEXT("Other slot ids are kept verbatim"), LegacyTrack->GetPropertyName(), FName(TEXT("EffectMaterial")));

	UMovieScene* MovieScene = Animation->GetMovieScene();
	const FGuid BindingGuid = MovieScene->AddPossessable(TEXT("ImageVisual"), UDreamImage::StaticClass());
	UMovieSceneTrack* Added = MovieScene->AddTrack(UMovieSceneDreamUIMaterialTrack::StaticClass(), BindingGuid);
	UMovieSceneDreamUIMaterialTrack* MaterialTrack = Cast<UMovieSceneDreamUIMaterialTrack>(Added);
	if (!TestNotNull(TEXT("Material track added to a DreamUI MovieScene"), MaterialTrack)) return false;
	MaterialTrack->SetPropertyName(TEXT("Brush.ResourceObject"));

	UMovieSceneSection* Section = MaterialTrack->CreateNewSection();
	if (TestNotNull(TEXT("Material track creates a section"), Section))
	{
		TestNotNull(TEXT("Section is a parameter section"), Cast<UMovieSceneParameterSection>(Section));
		MaterialTrack->AddSection(*Section);
		TestTrue(TEXT("Track holds its section"), MaterialTrack->GetAllSections().Contains(Section));
	}
	TestTrue(TEXT("FindTracks finds the track for this binding and slot"),
		MovieScene->FindTracks(UMovieSceneDreamUIMaterialTrack::StaticClass(), BindingGuid, TEXT("Brush.ResourceObject")).Contains(MaterialTrack));
	return true;
}

#endif
