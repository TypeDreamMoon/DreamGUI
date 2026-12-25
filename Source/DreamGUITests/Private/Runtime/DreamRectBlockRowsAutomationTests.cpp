// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamRectBlock.h"
#include "DreamUIRender/DreamUIRenderStats.h"
#include "HAL/IConsoleManager.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIDataAsTexture.h"
#include "Core/DreamUIGeometry.h"
#include "Core/DreamUIManager.h"
#include "Engine/World.h"
#include "UObject/UnrealType.h"

#include "Lifecycle/DreamLifecycleFixtures.h"

/*
 * A rect block keeps its shape -- corners, border, gradients, shadows -- in a row of a data texture its material
 * reads. The rows used to live in the rect block data asset from the project settings, which every world shares: the
 * editor's world, each play session's copy of it, every preview. A rect block in one world grew the texture the others
 * drew with, and rows a play session never gave back were still taken in the next one. Each world's UI manager keeps
 * its own now, one set for each rect block data asset its rect blocks use.
 */
namespace DreamRectBlockRowsTestLocal
{
	UDreamRectBlock* MakeRectBlock(UWorld* InWorld)
	{
		UDreamWidget* Widget = NewObject<UDreamWidget>(InWorld, NAME_None, RF_Transient);
		Widget->SetWidth(100.0f);
		Widget->SetHeight(100.0f);
		Widget->OnRegister();
		return Widget->CreateNewVisual<UDreamRectBlock>();
	}

	/** One of a rect block's object properties, by name: the two here are not the rect block's to hand out. */
	UObject* PropertyOf(const UDreamRectBlock* InBlock, const TCHAR* InName)
	{
		const FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(UDreamRectBlock::StaticClass(), InName);
		return Property != nullptr && InBlock != nullptr ? Property->GetObjectPropertyValue_InContainer(InBlock) : nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRectBlockRowsPerWorldTest,
	"DreamGUI.RectBlock.EachWorldKeepsItsRectBlocksShapesInRowsOfItsOwn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamRectBlockRowsPerWorldTest::RunTest(const FString& Parameters)
{
	using namespace DreamRectBlockRowsTestLocal;
	DreamTests::Lifecycle::FScopedWorld First(EWorldType::Game);
	DreamTests::Lifecycle::FScopedWorld Second(EWorldType::Game);
	if (!TestNotNull(TEXT("A first world"), First.World) || !TestNotNull(TEXT("A second world"), Second.World))
	{
		return false;
	}
	UDreamRectBlock* FirstBlock = MakeRectBlock(First.World);
	UDreamRectBlock* FirstBlockAgain = MakeRectBlock(First.World);
	UDreamRectBlock* SecondBlock = MakeRectBlock(Second.World);
	if (!TestNotNull(TEXT("A rect block in the first world"), FirstBlock)
		|| !TestNotNull(TEXT("...and another"), FirstBlockAgain)
		|| !TestNotNull(TEXT("A rect block in the second world"), SecondBlock))
	{
		return false;
	}
	const UObject* FirstRows = PropertyOf(FirstBlock, TEXT("DataRows"));
	const UObject* FirstRowsAgain = PropertyOf(FirstBlockAgain, TEXT("DataRows"));
	const UObject* SecondRows = PropertyOf(SecondBlock, TEXT("DataRows"));
	if (!TestNotNull(TEXT("The first world's rect block has rows"), FirstRows) || !TestNotNull(TEXT("...and so does the second's"), SecondRows))
	{
		return false;
	}
	TestTrue(TEXT("Two rect blocks of one world share its rows"), FirstRows == FirstRowsAgain);
	TestTrue(TEXT("A rect block of another world has rows of its own"), FirstRows != SecondRows);
	TestTrue(TEXT("Each world's rows are its UI manager's"),
		FirstRows->GetOuter() == UDreamUIManagerWorldSubsystem::GetInstance(First.World)
		&& SecondRows->GetOuter() == UDreamUIManagerWorldSubsystem::GetInstance(Second.World));
	TestTrue(TEXT("...and neither is the rect block data asset the worlds share"),
		FirstRows != PropertyOf(FirstBlock, TEXT("RectBlockData")) && SecondRows != PropertyOf(SecondBlock, TEXT("RectBlockData")));
	const UDreamUIDataAsTexture* Rows = Cast<UDreamUIDataAsTexture>(FirstRows);
	TestTrue(TEXT("The rows have a texture to draw with"), Rows != nullptr && Rows->GetDataTexture() != nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRectTintRowsTest,
	"DreamGUI.RectBlock.VertexTintPreservesTheShapeRowAndConcurrentEdits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamRectTintRowsTest::RunTest(const FString& Parameters)
{
	using namespace DreamUIRenderStats;
	DreamTests::Lifecycle::FScopedWorld Scene(EWorldType::Game);
	auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Scene.World);
	if (!TestNotNull(TEXT("UI manager"), Manager)) return false;
	UDreamWidget* Root = NewObject<UDreamWidget>(Scene.World, NAME_None, RF_Transient);
	Root->SetSizeDelta(FVector2D(400, 400));
	Root->OnRegister();
	UDreamCanvas* Canvas = Root->AddComponent<UDreamCanvas>();
	Canvas->SetRenderMode(EDreamRenderMode::WorldSpace_DreamUI);
	UDreamWidget* Child = NewObject<UDreamWidget>(Scene.World, NAME_None, RF_Transient);
	Child->SetSizeDelta(FVector2D(80, 40));
	Child->SetRenderLayerMode(EDreamWidgetRenderLayer::Never);
	Child->OnRegister();
	Child->TrySetParent(Root, false);
	UDreamRectBlock* Face = Child->CreateNewVisual<UDreamRectBlock>();
	Face->SetSoftEdge(true);
	Face->SetEnableOuterShadow(true);
	Face->SetOuterShadowSize(4.0f);
	auto Frame = [Manager]()
	{
		constexpr int32 RowWrites = static_cast<int32>(ECounter::DataTextureUpdates);
		const int64 Before = TakeSnapshot(false).Counters[RowWrites];
		++GFrameCounter;
		Manager->Tick(1.0f / 60.0f);
		Manager->SubmitCanvasDrawCall();
		return TakeSnapshot(false).Counters[RowWrites] - Before;
	};
	Frame();
	Frame();
	Frame();
	const int64 Still = Frame();
	const FDreamUIGeometry BeforeTint = *Face->GetGeometry();
	Face->SetColor(FColor::Blue);
	const int64 Recoloured = Frame();
	const FDreamUIGeometry& Tinted = *Face->GetGeometry();
	if (!TestEqual(TEXT("An established rect has a quad"), BeforeTint.Vertices.Num(), 4)
		|| !TestEqual(TEXT("Tint keeps all four vertices"), Tinted.Vertices.Num(), 4)) return false;
	TestTrue(TEXT("Tint preserves topology"), Tinted.Triangles == BeforeTint.Triangles);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const auto& Vertex = Tinted.Vertices[Index];
		const auto& Original = BeforeTint.Vertices[Index];
		TestEqual(TEXT("The final tint reaches each vertex"), Vertex.Color, Face->GetFinalColor());
		TestTrue(TEXT("Positions, sprite UVs and shape and widget row links stay intact"),
			Vertex.Position == Original.Position && Vertex.TextureCoordinate[0] == Original.TextureCoordinate[0]
			&& Vertex.TextureCoordinate[1] == Original.TextureCoordinate[1] && Vertex.TextureCoordinate[2] == Original.TextureCoordinate[2]
			&& Vertex.TextureCoordinate[3] == Original.TextureCoordinate[3]);
	}
	IConsoleVariable* FastTint = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DreamUI.RectTintOnly"));
	if (!TestNotNull(TEXT("Fast tint switch"), FastTint)) return false;
	if (FastTint->GetInt() != 0)
	{
		TestEqual(TEXT("Vertex-only tint does not upload the shape"), Recoloured, Still);
	}
	Child->SetRenderTransformAngle(31.0f);
	Face->SetColor(FColor::Red);
	Frame();
	TestTrue(TEXT("A tint and transform take effect in the same frame"),
		Face->GetGeometry()->Vertices[0].Position != BeforeTint.Vertices[0].Position
		&& Face->GetGeometry()->Vertices[0].Color == Face->GetFinalColor());
	Face->SetBodyColor(FColor::Green);
	Face->SetColor(FColor::White);
	TestTrue(TEXT("Tint preserves a simultaneous body colour write"), Frame() > Still);
	Face->SetColor(FColor::Blue);
	Face->SetCornerRadius(FVector4(4, 5, 6, 7));
	TestTrue(TEXT("An explicit shape edit survives a tint in the same frame"), Frame() > Still);
	Child->SetWidth(96.0f);
	TestTrue(TEXT("A resize updates dimensions in the row"), Frame() > Still);
	TestEqual(TEXT("No repeated upload on the next unchanged frame"), Frame(), Still);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamRectRowBatchTest,
	"DreamGUI.RectBlock.RootPassBatchesOnlyTheWorldsUnclaimedRows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamRectRowBatchTest::RunTest(const FString& Parameters)
{
	using namespace DreamRectBlockRowsTestLocal;
	DreamTests::Lifecycle::FScopedWorld Scene(EWorldType::Game);
	auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Scene.World);
	UDreamRectBlock* Block = MakeRectBlock(Scene.World);
	auto* Rows = Cast<UDreamUIDataAsTexture>(PropertyOf(Block, TEXT("DataRows")));
	if (!TestNotNull(TEXT("UI manager"), Manager) || !TestNotNull(TEXT("Shape store"), Rows)) return false;
	const uint64 Initial = Manager->GetRectRowBatchPasses();
	Manager->SetRectRowBatchingOverride(false);
	Manager->Tick(1.0f / 60.0f);
	TestEqual(TEXT("Opt-out is respected"), Manager->GetRectRowBatchPasses(), Initial);
	Manager->SetRectRowBatchingOverride(true);
	Rows->PrepareForBatchUpdate();
	Manager->Tick(1.0f / 60.0f);
	TestTrue(TEXT("The caller retains ownership of its batch"), Rows->GetIsBatchUpdateMode());
	TestEqual(TEXT("No flush of foreign batches"), Manager->GetRectRowBatchPasses(), Initial);
	if (Rows->GetIsBatchUpdateMode()) Rows->Flush();
	Manager->Tick(1.0f / 60.0f);
	TestEqual(TEXT("One pass for the same store"), Manager->GetRectRowBatchPasses(), Initial + 1);
	TestFalse(TEXT("Scope ends before rendering"), Rows->GetIsBatchUpdateMode());
	return true;
}

#endif
