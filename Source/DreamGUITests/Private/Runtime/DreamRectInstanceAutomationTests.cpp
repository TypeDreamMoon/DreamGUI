// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "Core/DreamUIDrawCall.h"
#include "Core/Components/DreamCanvas.h"
#include "DreamUIRender/DreamUIMeshVertex.h"
#include "DreamUIRender/IDreamUIRendererPrimitive.h"

namespace DreamRectInstanceTests
{
	TSharedPtr<FDreamUIGeometry> Quad(int32 Row)
	{
		auto Geo = MakeShared<FDreamUIGeometry>();
		Geo->bUseRectInstancing = true;
		Geo->BoundsMin2DInCanvasSpace = FVector2D(-2.0, -3.0);
		Geo->BoundsMax2DInCanvasSpace = FVector2D(2.0, 3.0);
		Geo->TransformRelativeToCanvas = FTransform::Identity;
		Geo->Triangles = { 0, 3, 2, 0, 1, 3 };
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const float U = static_cast<float>(Index & 1), V = static_cast<float>(Index >> 1);
			FDreamUIMeshVertex& Vertex = Geo->Vertices.Emplace_GetRef(FVector3f(1.0f, -2.0f + U * 4.0f, -3.0f + V * 6.0f), FColor(7, 55, 99, 128));
			Vertex.TextureCoordinate[0] = FVector2f(-0.5f + U * 2.0f, 1.25f - V * 1.5f);
			Vertex.TextureCoordinate[1].X = 7.0f;
			Vertex.TextureCoordinate[2] = FVector2f(0.125f + U * 0.25f, 0.75f - V * 0.5f);
			Vertex.TextureCoordinate[3].X = static_cast<float>(Row);
		}
		return Geo;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamRectInstancePackingTest,
	"DreamGUI.Render.RectInstances.PackOnlyUnmodifiedAlphaQuadsInBatchOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamRectInstancePackingTest::RunTest(const FString& Parameters)
{
	using namespace DreamRectInstanceTests;
	auto First = Quad(21);
	auto Second = Quad(13);
	FDreamUIDrawCall Draw(EDreamUIDrawCallType::BatchMesh);
	Draw.BatchMeshGeometryArray = { First, Second };
	auto Pack = [&]() { return FDreamUIDrawCall::BuildRectInstances(Draw.BatchMeshGeometryArray); };
	auto Snapshot = Pack();
	if (!TestTrue(TEXT("Both opted-in quads were packed"), Snapshot && Snapshot->Instances.Num() == 2))
	{
		return false;
	}
	const auto& Rect = Snapshot->Instances[0];
	TestTrue(TEXT("Independent shape rows keep their order"), Rect.OriginAndRow.W == 21.0f && Snapshot->Instances[1].OriginAndRow.W == 13.0f);
	TestTrue(TEXT("The soft edge and sprite atlas are distinct boxes"), Rect.RectUV == FVector4f(-0.5f, 1.25f, 1.5f, -0.25f)
		&& Rect.SpriteUV == FVector4f(0.125f, 0.75f, 0.375f, 0.25f));
	TestTrue(TEXT("Widget index and alpha survive packing"), Rect.AxisUAndWidget.W == 7.0f && Rect.Color == FColor(7, 55, 99, 128));
	TestTrue(TEXT("Unclipped rectangles may move into a common space"), Snapshot->bCanMerge);
	FDreamUIGeometry Prepared;
	Prepared.CopyDataForPrepare(*Second);
	TestTrue(TEXT("The worker copy retains the opt-in"), Prepared.bUseRectInstancing && Second->MatchesDataForPrepare(Prepared));
	auto Copy = MakeShared<FDreamUIGeometry>();
	Copy->CopyDataForPrepare(*Second);
	const TArray<TSharedPtr<const FDreamUIGeometry>> BeforeClip{ First, Copy };
	Second->bRectHasClip = true;
	FDreamUIDrawCall::FSectionPatch Patch;
	TestTrue(TEXT("Matching vertex bytes still propagate instance eligibility changes"),
		FDreamUIDrawCall::GeometryListsShareLayout(BeforeClip, Draw.BatchMeshGeometryArray, &Patch)
		&& Patch.ChangedVertices == 4);
	Snapshot = Pack();
	TestFalse(TEXT("Acquiring a clip invalidates the snapshot"), Second->MatchesDataForPrepare(Prepared));
	TestTrue(TEXT("A clipped widget still instances inside its own canvas"), Snapshot && !Snapshot->bCanMerge);
	Second->bRectHasClip = false;
	Second->RenderLayerRow = 3;
	Snapshot = Pack();
	TestTrue(TEXT("A render layer also needs its own canvas"), Snapshot && !Snapshot->bCanMerge);
	Second->RenderLayerRow = 0;
	Second->bUseRectInstancing = false;
	TestFalse(TEXT("A plain element cannot join an instanced draw"), Draw.CanConsumeUIGeometryForBatchMesh(*Second));
	TestFalse(TEXT("One opt-out falls back as a whole"), Pack().IsValid());
	Second->bUseRectInstancing = true;
	Second->BlendMode = EDreamUIBlendMode::Difference;
	TestFalse(TEXT("A backdrop blend stays a mesh"), Pack().IsValid());
	Second->BlendMode = EDreamUIBlendMode::Alpha;
	Second->Vertices[3].Position.X += 1.0f;
	TestFalse(TEXT("A deformed corner stays a mesh"), Pack().IsValid());
	Second->Vertices[3].Position.X -= 1.0f;
	Second->Vertices[0].Color.A = 0;
	TestFalse(TEXT("A colour gradient in the vertices stays a mesh"), Pack().IsValid());
	Second->Vertices[0].Color.A = 128;
	Second->Triangles.Swap(1, 2);
	TestFalse(TEXT("Different winding stays a mesh"), Pack().IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamRectInstanceToggleTest,
	"DreamGUI.Render.RectInstances.SplitAndRejoinMatchingQuadsWithoutChangingVertices",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamRectInstanceToggleTest::RunTest(const FString& Parameters)
{
	using namespace DreamRectInstanceTests;
	auto First = Quad(2);
	auto Last = Quad(3);
	TArray<FDreamUIDrawCall> Draws;
	auto Rebatch = [&]()
	{
		TArray<FDreamUIRenderData> Entries;
		for (const auto& Source : { First, Last })
		{
			auto Prepared = MakeShared<FDreamUIGeometry>();
			Prepared->CopyDataForPrepare(*Source);
			Entries.Emplace_GetRef(EDreamUIDrawCallType::BatchMesh).BatchMeshGeometry = Prepared;
		}
		UDreamCanvas::BatchDrawCallAsync(FVector2D(-64, -64), FVector2D(64, 64), Entries, Draws, false, nullptr);
	};
	Rebatch();
	if (!TestEqual(TEXT("Same atlas, both enabled"), Draws.Num(), 1))
	{
		return false;
	}
	const auto Enabled = Draws[0].BatchMeshGeometryArray.Last();
	Last->bUseRectInstancing = false;
	TestFalse(TEXT("The opt-out invalidates the prepared snapshot"), Last->MatchesDataForPrepare(*Enabled));
	Rebatch();
	if (!TestEqual(TEXT("The two quads now need different streams"), Draws.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("Only the original rectangle still packs"), FDreamUIDrawCall::BuildRectInstances(Draws[0].BatchMeshGeometryArray).IsValid()
		&& !FDreamUIDrawCall::BuildRectInstances(Draws[1].BatchMeshGeometryArray).IsValid());
	First->bUseRectInstancing = false;
	Rebatch();
	if (!TestEqual(TEXT("Both off, one ordinary mesh"), Draws.Num(), 1))
	{
		return false;
	}
	TestFalse(TEXT("The ordinary mesh has no stale instance stream"), FDreamUIDrawCall::BuildRectInstances(Draws[0].BatchMeshGeometryArray).IsValid());
	First->bUseRectInstancing = true;
	Last->bUseRectInstancing = true;
	Rebatch();
	TestTrue(TEXT("Restoring the key restores the batch without a colour change"), Draws.Num() == 1
		&& FDreamUIDrawCall::BuildRectInstances(Draws[0].BatchMeshGeometryArray).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamRectInstanceAndroidVulkanTest,
	"DreamGUI.Render.RectInstances.CookBothAndroidVulkanVariantsWithoutEnablingDesktopMobilePreviews",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamRectInstanceAndroidVulkanTest::RunTest(const FString& Parameters)
{
	for (bool bAnimate : { false, true })
	{
		FDreamUIRectVS::FPermutationDomain Permutation;
		Permutation.Set<FDreamUIRectVS::FAnimate>(bAnimate);
		auto Cooks = [&Permutation](EShaderPlatform Platform)
		{
			return FDreamUIRectVS::ShouldCompilePermutation(FGlobalShaderPermutationParameters(
				NAME_None, Platform, Permutation.ToDimensionValueId()));
		};
		TestTrue(bAnimate ? TEXT("Cook Android Vulkan animation") : TEXT("Cook Android Vulkan static instances"),
			Cooks(SP_VULKAN_ES3_1_ANDROID));
		// An editor installation may omit shader metadata for an optional target module.
		for (EShaderPlatform Platform : { SP_VULKAN_PCES3_1, SP_PCD3D_ES3_1, SP_OPENGL_ES3_1_ANDROID })
		{
			if (FDataDrivenShaderPlatformInfo::IsValid(Platform))
			{
				TestFalse(TEXT("No new ES3.1 shader on other targets"), Cooks(Platform));
			}
			TestFalse(TEXT("Desktop mobile previews and Android OpenGL use the mesh path"),
				FDreamUIRectVS::SupportsRuntime(Platform, ERHIFeatureLevel::ES3_1));
		}
		if (FDataDrivenShaderPlatformInfo::IsValid(SP_PCD3D_SM5))
		{
			TestTrue(TEXT("Keep the desktop SM5 shaders"), Cooks(SP_PCD3D_SM5));
			TestTrue(TEXT("Keep desktop SM5 instances"), FDreamUIRectVS::SupportsRuntime(SP_PCD3D_SM5, ERHIFeatureLevel::SM5));
		}
	}
	TestEqual(TEXT("Cooking Android shaders does not activate them in the desktop editor"),
		FDreamUIRectVS::SupportsRuntime(SP_VULKAN_ES3_1_ANDROID, ERHIFeatureLevel::ES3_1), PLATFORM_ANDROID != 0);
	TestFalse(TEXT("A mismatched feature level cannot select the Android ES3.1 shader"),
		FDreamUIRectVS::SupportsRuntime(SP_VULKAN_ES3_1_ANDROID, ERHIFeatureLevel::SM5));
	TestFalse(TEXT("A desktop shader platform cannot opt an ES3.1 view in"),
		FDreamUIRectVS::SupportsRuntime(SP_PCD3D_SM5, ERHIFeatureLevel::ES3_1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamRectInstanceStreamTest,
	"DreamGUI.Render.RectInstances.UseTwoVertexStreamsAndInvalidateMovedOrReorderedWorldRuns",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamRectInstanceStreamTest::RunTest(const FString& Parameters)
{
	using namespace DreamRectInstanceTests;
	FVertexDeclarationElementList Elements;
	FDreamUIRectInstanceDeclaration::MakeElements(Elements);
	if (!TestTrue(TEXT("The corner and six rectangle attributes are present"), Elements.Num() >= 7))
	{
		return false;
	}
	TestTrue(TEXT("Only the shared corners advance per vertex"), Elements[0].StreamIndex == 0 && !Elements[0].bUseInstanceIndex);
	for (int32 Index = 1; Index < Elements.Num(); ++Index)
	{
		TestTrue(TEXT("Every other attribute advances once per instance"), Elements[Index].StreamIndex == 1
			&& Elements[Index].bUseInstanceIndex && Elements[Index].Stride == sizeof(FDreamUIRectInstance));
	}

	TArray<FDreamUIMeshBatchContainer> Batches;
	FDreamUIWorldRectRun Run;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		auto& Batch = Batches.AddDefaulted_GetRef();
		auto* State = new FDreamUISectionDrawState();
		Batch.State = State;
		State->RectInstances = FDreamUIDrawCall::BuildRectInstances({ Quad(Index) });
		if (!State->RectInstances)
		{
			AddError(TEXT("The reference quad must pack"));
			return false;
		}
		Batch.Mesh.ReverseCulling = false;
		Run.Entries.Add(FDreamUIWorldRectRun::FEntry{ State->RectInstances, Batch.LocalToWorld });
	}
	TestTrue(TEXT("Unchanged streams are reusable"), Run.Matches(MakeConstArrayView(Batches)));
	TestTrue(TEXT("Compatible neighbouring roots can merge"), FDreamUIWorldRectRun::Compatible(Batches[0], Batches[1]));
	Batches[1].Mesh.ReverseCulling = true;
	TestFalse(TEXT("Opposite culling is a boundary"), FDreamUIWorldRectRun::Compatible(Batches[0], Batches[1]));
	Batches[1].Mesh.ReverseCulling = false;
	Run.Entries.Swap(0, 1);
	TestFalse(TEXT("Reordering invalidates a stream"), Run.Matches(MakeConstArrayView(Batches)));
	Run.Entries.Swap(0, 1);
	const FVector Origin(1.e10, 2.e10, -3.e10);
	const FTransform Transform(FRotator(11, 19, -4), Origin + FVector(0.25, 40.0, -30.0), FVector(1, 2, 3));
	Batches[1].LocalToWorld = Transform.ToMatrixWithScale();
	TestFalse(TEXT("Motion invalidates a stream"), Run.Matches(MakeConstArrayView(Batches)));
	TestFalse(TEXT("Very distant roots do not share float coordinates"), FDreamUIWorldRectRun::Compatible(Batches[0], Batches[1]));
	const auto Rect = FDreamUIWorldRectRun::Rebase(Batches[1].State->RectInstances->Instances[0], Batches[1].LocalToWorld, Origin, 5.0f);
	TestTrue(TEXT("The run's widget record and each shape's own row survive rebasing"), Rect.AxisUAndWidget.W == 5.0f && Rect.OriginAndRow.W == 1.0f);
	const auto Corner = Rect.OriginAndRow + Rect.AxisUAndWidget + Rect.AxisVAndLayer;
	TestTrue(TEXT("A tilted panel retains its fourth corner even far from the world origin"),
		FVector(Corner.X, Corner.Y, Corner.Z).Equals(Transform.TransformPosition(FVector(1, 2, 3)) - Origin, 0.0001));
	return true;
}

#endif
