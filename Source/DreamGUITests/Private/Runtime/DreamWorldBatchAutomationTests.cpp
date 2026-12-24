// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIDrawCall.h"
#include "Core/DreamUIManager.h"
#include "Core/DreamUIMesh/DreamUIMeshComponent.h"
#include "Engine/World.h"
#include "Extensions/DreamWorldBatch.h"
#include "Lifecycle/DreamLifecycleFixtures.h"
#include "RHI/DreamGalleryStage.h"
#include "RHI/DreamPixelProbe.h"

namespace DreamWorldBatchTestLocal
{
	struct FStage
	{
		DreamTests::Lifecycle::FScopedWorld World{ EWorldType::Game };
		UDreamUIManagerWorldSubsystem* Manager = nullptr;
		UDreamCanvas* Canvas = nullptr;
		UDreamWidget* Holder = nullptr;
		UDreamWorldBatch* Visual = nullptr;

		bool Build(FAutomationTestBase& Test, EDreamRenderMode Mode)
		{
			Manager = UDreamUIManagerWorldSubsystem::GetInstance(World.World);
			UDreamWidget* Root = NewObject<UDreamWidget>(World.World, NAME_None, RF_Transient);
			Root->SetWidth(800.0f);
			Root->SetHeight(600.0f);
			Root->OnRegister();
			Canvas = Root->AddComponent<UDreamCanvas>();
			if (!Test.TestNotNull(TEXT("A game world manager"), Manager) || !Test.TestNotNull(TEXT("A world canvas"), Canvas))
			{
				return false;
			}
			Canvas->SetRenderMode(Mode);
			Holder = NewObject<UDreamWidget>(World.World, NAME_None, RF_Transient);
			Holder->SetWidth(200.0f);
			Holder->SetHeight(100.0f);
			Holder->OnRegister();
			Holder->TrySetParent(Root, false);
			Holder->SetAnchoredPosition(FVector2D(40.0, 20.0));
			Visual = Holder->CreateNewVisual<UDreamWorldBatch>();
			return Test.TestNotNull(TEXT("A batch visual"), Visual);
		}

		void Frames(int32 Count = 3)
		{
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Manager->Tick(1.0f / 30.0f);
				Manager->SubmitCanvasDrawCall();
			}
		}

		int32 DrawCount() const
		{
			int32 Count = 0;
			for (const FDreamUIDrawCall& Draw : Canvas->GetCurrentDrawCalls())
			{
				Count += Draw.Type == EDreamUIDrawCallType::DirectMesh && Draw.DirectMeshVisualObject.Get() == Visual ? 1 : 0;
			}
			return Count;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldBatchOrderTest,
	"DreamGUI.WorldBatch.IdUpdatesAndRemovalsPreserveTransparentOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWorldBatchOrderTest::RunTest(const FString& Parameters)
{
	DreamWorldBatchTestLocal::FStage Stage;
	if (!Stage.Build(*this, EDreamRenderMode::WorldSpace))
	{
		return false;
	}
	UDreamWorldBatch* Batch = Stage.Visual;
	TestFalse(TEXT("The visual leaves input to the widgets below it"), Batch->GetRaycastTarget());
	TestFalse(TEXT("An empty batch has no section"), Batch->HaveValidData());
	FDreamWorldBatchItem Bar;
	Bar.Id = 92;
	Bar.LocalTransform.SetTranslation(FVector(7.0, 10.0, 30.0));
	Bar.Progress = 0.5f;
	FDreamWorldBatchItem Icon;
	Icon.Id = 3;
	Icon.Shape = EDreamWorldBatchShape::Icon;
	Icon.bStatic = true;
	Icon.Color = FColor(255, 0, 0, 128);
	Icon.UVMin = FVector2D(0.25, 0.25);
	Icon.UVMax = FVector2D(0.5, 0.75);
	FDreamWorldBatchItem Last = Icon;
	Last.Id = 1;
	Last.Color = FColor::Blue;
	Last.bStatic = false;
	TestEqual(TEXT("Bulk insertion accepts three unique keys"), Batch->SetItems({ Bar, Icon, Last }), 3);
	Stage.Frames();
	TestEqual(TEXT("Mixed shapes and static runs share a draw"), Stage.DrawCount(), 1);
	const auto Section = Batch->GetMeshSegment(0);
	if (!TestTrue(TEXT("Two bar quads and two icon quads"), Section.IsValid() && Section->ValidVerticesNum == 16
		&& Section->ValidTriangleIndicesNum == 24))
	{
		return false;
	}
	TestTrue(TEXT("The track starts at the widget offset plus the local marker offset"),
		Section->Vertices[0].Position.Equals(FVector3f(7, 0, 46)));
	TestTrue(TEXT("The half fill ends at the bar centre"), Section->Vertices[5].Position.Equals(FVector3f(7, 50, 46)));
	TestEqual(TEXT("The static icon follows the bar"), Section->Vertices[8].Color, Icon.Color);
	TestEqual(TEXT("The final dynamic icon stays last"), Section->Vertices[12].Color, Last.Color);
	TestTrue(TEXT("Bottom left uses the lower atlas V"), Section->Vertices[8].TextureCoordinate[0].Equals(FVector2f(0.25f, 0.75f)));
	TestEqual(TEXT("Every shape uses the widget record"), Section->Vertices[15].TextureCoordinate[1].X,
		static_cast<float>(Batch->GetWidgetPropertyDataStartPosition()));
	TestFalse(TEXT("Icons have no progress"), Batch->SetProgress(Icon.Id, 0.0f));
	TestFalse(TEXT("An unknown key cannot move"), Batch->SetItemTransform(99, FTransform::Identity));
	Bar.Size.X = -1;
	TestFalse(TEXT("Invalid replacement refused"), Batch->SetItem(Bar));
	FDreamWorldBatchItem Read;
	TestTrue(TEXT("Old size survived the invalid write"), Batch->GetItem(Bar.Id, Read) && Read.Size.X == 100.0);
	TestTrue(TEXT("An out-of-range progress is accepted and clamped"), Batch->SetProgress(Bar.Id, 2.0f)
		&& Batch->GetItem(Bar.Id, Read) && Read.Progress == 1.0f);
	TestTrue(TEXT("Remove the first marker"), Batch->RemoveItem(Bar.Id));
	TestFalse(TEXT("The key is gone"), Batch->RemoveItem(Bar.Id));
	Stage.Frames();
	TestTrue(TEXT("Removing the first marker preserves the order of the others"),
		Section->ValidVerticesNum == 8 && Section->Vertices[0].Color == Icon.Color && Section->Vertices[4].Color == Last.Color);
	Batch->ClearItems();
	Stage.Frames();
	TestEqual(TEXT("Clearing withdraws the entire draw"), Stage.DrawCount(), 0);
	TestEqual(TEXT("No static item remains"), Batch->GetBatchStats().StaticItemCount, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldBatchRefreshTest,
	"DreamGUI.WorldBatch.OneProgressChangeOnlyRebuildsItsDynamicBlock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWorldBatchRefreshTest::RunTest(const FString& Parameters)
{
	DreamWorldBatchTestLocal::FStage Stage;
	if (!Stage.Build(*this, EDreamRenderMode::WorldSpace_DreamUI))
	{
		return false;
	}
	UDreamWorldBatch* Batch = Stage.Visual;
	for (int32 Index = 0; Index < 1040; ++Index)
	{
		FDreamWorldBatchItem Item;
		Item.Id = Index;
		Item.bStatic = Index < 1024;
		Batch->SetItem(Item);
	}
	Stage.Frames();
	const auto Section = Batch->GetMeshSegment(0);
	if (!TestTrue(TEXT("1040 bars share one section"), Stage.DrawCount() == 1 && Section.IsValid()
		&& Section->ValidVerticesNum == 1040 * 8 && Section->SourceGeometries.Num() == 10))
	{
		return false;
	}
	const auto StaticBlock = Section->SourceGeometries[0];
	const auto UntouchedDynamic = Section->SourceGeometries[9];
	const auto Initial = Batch->GetBatchStats();
	TestEqual(TEXT("Static items counted"), Initial.StaticItemCount, 1024);
	Batch->SetProgress(1024, 0.75f);
	Batch->SetProgress(1024, 0.25f);
	Stage.Frames(1);
	const auto Edited = Batch->GetBatchStats();
	TestEqual(TEXT("Two edits in one frame rebuild eight bars once"), Edited.RebuiltItems - Initial.RebuiltItems, int64(8));
	TestTrue(TEXT("Static and untouched dynamic blocks retain their exact snapshots"),
		StaticBlock == Section->SourceGeometries[0] && UntouchedDynamic == Section->SourceGeometries[9]);
	TestTrue(TEXT("The final progress reached the section"), FMath::IsNearlyEqual(Section->Vertices[1024 * 8 + 5].Position.Y, 15.0f));
	if (Section->RenderProxy != nullptr)
	{
		TestEqual(TEXT("The live proxy receives a single patch"), Edited.SectionPatches - Initial.SectionPatches, int64(1));
		TestEqual(TEXT("Only 64 vertices submitted"), Edited.SubmittedVertices - Initial.SubmittedVertices, int64(64));
		TestEqual(TEXT("No indices resubmitted"), Edited.SubmittedIndices, Initial.SubmittedIndices);
	}
	Batch->SetProgress(1024, 0.25f);
	Stage.Frames();
	const auto Idle = Batch->GetBatchStats();
	TestEqual(TEXT("An unchanged value and idle frames rebuild nothing"), Idle.RebuiltItems, Edited.RebuiltItems);
	TestEqual(TEXT("Idle frames submit no vertices"), Idle.SubmittedVertices, Edited.SubmittedVertices);
	const FBox Before = Section->BoundingBox;
	Batch->SetItemTransform(1024, FTransform(FVector(0, 1000, 0)));
	Stage.Frames();
	TestTrue(TEXT("A marker moving beyond the widget grows the world box"), Section->BoundingBox.Max.Y > Before.Max.Y + 900.0);
	Stage.Holder->SetAnchoredPosition(FVector2D(80.0, 20.0));
	Stage.Frames();
	TestTrue(TEXT("A move of the whole widget also moves its static markers"),
		FMath::IsNearlyEqual(Section->Vertices[0].Position.Y, 30.0f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldBatchSegmentsTest,
	"DreamGUI.WorldBatch.GrowthAndShrinkKeepEveryIndexInItsOwnSegment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamWorldBatchSegmentsTest::RunTest(const FString& Parameters)
{
	DreamWorldBatchTestLocal::FStage Stage;
	if (!Stage.Build(*this, EDreamRenderMode::WorldSpace))
	{
		return false;
	}
	FDreamWorldBatchItem Item;
	Item.bStatic = true;
	for (int32 Index = 0; Index < 2049; ++Index)
	{
		Item.Id = Index;
		Stage.Visual->SetItem(Item);
	}
	Stage.Frames();
	const auto First = Stage.Visual->GetMeshSegment(0);
	const auto Second = Stage.Visual->GetMeshSegment(1);
	if (!TestTrue(TEXT("The extra bar owns the next draw"), Stage.DrawCount() == 2 && First.IsValid() && Second.IsValid()
		&& First->ValidVerticesNum == 2048 * 8 && Second->ValidVerticesNum == 8))
	{
		return false;
	}
	TestEqual(TEXT("Last local index of a full segment"), int32(First->TriangleIndices[First->ValidTriangleIndicesNum - 1]), 2048 * 8 - 1);
	TestEqual(TEXT("The next segment starts at zero"), int32(Second->TriangleIndices[0]), 0);
	Stage.Visual->RemoveItem(2048);
	Stage.Frames();
	TestEqual(TEXT("Removed the extra draw"), Stage.DrawCount(), 1);
	Item.Shape = EDreamWorldBatchShape::Icon;
	Item.Id = 0;
	Stage.Visual->SetItem(Item);
	Stage.Frames();
	TestEqual(TEXT("Changing shape replaces its topology"), First->ValidVerticesNum, 2048 * 8 - 4);
	TestEqual(TEXT("The next bar's first index follows one icon quad"), int32(First->TriangleIndices[6]), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamWorldBatchPixelTest,
	"DreamGUI.WorldBatch.SharedAtlasDrawsBarsAndIconsAndPatchesTheFill",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamWorldBatchPixelTest::RunTest(const FString& Parameters)
{
	using namespace DreamGalleryStage;
	const FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		return false;
	}
	Stage->UseBuiltInShader(true);
	UDreamWidget* Holder = Stage->AddWidget(TEXT("Markers"), FVector2D(220, 140), FVector2D::ZeroVector);
	UDreamWorldBatch* Batch = Holder->CreateNewVisual<UDreamWorldBatch>();
	UTexture2D* Atlas = Stage->MakeTexture(16, [](int32 X, int32 Y) { return X < 8 ? FColor::White : FColor::Blue; });
	if (!TestNotNull(TEXT("A visual"), Batch) || !TestNotNull(TEXT("A white and blue atlas"), Atlas))
	{
		return false;
	}
	Batch->SetAtlas(Atlas, FVector2D(0.25, 0.5));
	FDreamWorldBatchItem Bar;
	Bar.Color = FColor::Green;
	Bar.TrackColor = FColor::Red;
	Bar.Size = FVector2D(160, 32);
	Bar.Progress = 0.25f;
	Batch->SetItem(Bar);
	FDreamWorldBatchItem Icon;
	Icon.Id = 1;
	Icon.Shape = EDreamWorldBatchShape::Icon;
	Icon.Color = FColor::White;
	Icon.Size = FVector2D(24, 24);
	Icon.UVMin = FVector2D(0.6, 0.1);
	Icon.UVMax = FVector2D(0.9, 0.9);
	Icon.LocalTransform.SetTranslation(FVector(0, 0, 48));
	Icon.bStatic = true;
	Batch->SetItem(Icon);
	const TWeakObjectPtr<UDreamWorldBatch> Weak = Batch;
	const auto Before = MakeShared<FDreamWorldBatchStats>();
	auto CheckPixels = [this, Stage](FColor Middle)
	{
		TArray<FColor> Pixels;
		FIntPoint Size;
		if (TestTrue(TEXT("The shared mesh rendered"), Stage->ReadBack(Pixels, Size)))
		{
			FDreamPixelProbe::ExpectColorAt(*this, Pixels, Size, FIntPoint(68, 128), FColor::Green, 4, TEXT("Bar fill"));
			FDreamPixelProbe::ExpectColorAt(*this, Pixels, Size, FIntPoint(128, 128), Middle, 4, TEXT("Bar middle"));
			FDreamPixelProbe::ExpectColorAt(*this, Pixels, Size, FIntPoint(188, 128), FColor::Red, 4, TEXT("Bar track"));
			FDreamPixelProbe::ExpectColorAt(*this, Pixels, Size, FIntPoint(128, 80), FColor::Blue, 4, TEXT("Static atlas icon"));
		}
	};
	EnqueueFrames(Stage, 4);
	EnqueueFramesUntilStable(Stage);
	EnqueueDo([this, CheckPixels, Weak, Before]()
	{
		CheckPixels(FColor::Red);
		if (TestTrue(TEXT("The batch remains live"), Weak.IsValid()))
		{
			*Before = Weak->GetBatchStats();
			Weak->SetProgress(0, 0.75f);
		}
	});
	EnqueueFrames(Stage, 4);
	EnqueueFramesUntilStable(Stage);
	EnqueueDo([this, CheckPixels, Weak, Before]()
	{
		CheckPixels(FColor::Green);
		if (TestTrue(TEXT("The batch still owns its mesh"), Weak.IsValid()))
		{
			const auto After = Weak->GetBatchStats();
			TestEqual(TEXT("The bar alone was patched"), After.SubmittedVertices - Before->SubmittedVertices, int64(8));
			TestEqual(TEXT("The index buffer stayed in place"), After.SubmittedIndices, Before->SubmittedIndices);
			TestEqual(TEXT("One patch reached the live mesh"), After.SectionPatches - Before->SectionPatches, int64(1));
		}
	});
	EnqueueTearDown(Stage);
	return true;
}

#endif
