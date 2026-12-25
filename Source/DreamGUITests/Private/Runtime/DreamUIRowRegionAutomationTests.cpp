// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "CoreMinimal.h"
#include "Core/DreamUITextureRegions.h"
#include "Core/DreamUIDataAsTexture.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamTextureRegionsTest,
	"DreamGUI.DataRows.UploadSpansAreSparseOrBoundedlyDense",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamTextureRegionsTest::RunTest(const FString& Parameters)
{
	TBitArray<> Scratch;
	TArray<FIntPoint> Ranges;
	auto Take = [&](FDreamUITextureRegions& Dirty, int32 Pitch)
	{
		Ranges.Reset();
		Dirty.Visit(Pitch, [&](int32 First, int32 End) { Ranges.Emplace(First, End); });
	};
	FDreamUITextureRegions Sparse(Scratch, 16384);
	for (int32 Row : {16383, -1, 3, 1, 16384, 2, 3}) Sparse.Add(Row);
	Take(Sparse, 64);
	TestTrue(TEXT("Sparse updates skip duplicates, gaps and invalid rows"),
		Ranges.Num() == 2 && Ranges[0] == FIntPoint(1, 4) && Ranges[1] == FIntPoint(16383, 16384));
	TestEqual(TEXT("No height-sized scratch for a handful of rows"), Scratch.Num(), 0);
	FDreamUITextureRegions Dense(Scratch, 16384);
	for (int32 Row = 50; Row < 150; ++Row) if (Row % 4 != 0) Dense.Add(Row);
	Take(Dense, 64);
	TestTrue(TEXT("A dense update can include clean rows from the shadow image"),
		Ranges.Num() == 1 && Ranges[0] == FIntPoint(50, 150));
	Take(Dense, 16384);
	TestTrue(TEXT("Wide rows keep the overhead below the byte cap"), Ranges.Num() > 1);
	FDreamUITextureRegions Scattered(Scratch, 32768);
	for (int32 Row = 32766; Row >= 0; Row -= 192) Scattered.Add(Row);
	Take(Scattered, 64);
	TestEqual(TEXT("Scratch storage expands and forgets prior bits"), Ranges.Num(), 171);
	for (int32 I = 0; I < Ranges.Num(); ++I)
	{
		const int32 Row = 32766 - (170 - I) * 192;
		if (Ranges[I] != FIntPoint(Row, Row + 1))
		{
			AddError(TEXT("Unexpected run in a large scattered upload"));
			break;
		}
	}
	FDreamUITextureRegions Empty(Scratch, 32);
	Take(Empty, 64);
	TestTrue(TEXT("An empty update submits nothing"), Ranges.IsEmpty());
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamTextureRowReuseTest,
	"DreamGUI.DataRows.GrowthAndDuplicateReturnsNeverHandOutALiveRow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamTextureRowReuseTest::RunTest(const FString& Parameters)
{
	auto* Rows = NewObject<UDreamUIDataAsTexture>(GetTransientPackage(), NAME_None, RF_Transient);
	Rows->Init(4, EDreamUIDataAsTexturePixelFormat::R32, 4);
	for (int32 I = 0; I < 73; ++I)
	{
		if (Rows->RegisterBuffer() != I) return false;
	}
	Rows->UnregisterBuffer(9000);
	Rows->UnregisterBuffer(-1);
	for (int32 I = 0; I < 73; I += 2)
	{
		Rows->UnregisterBuffer(I);
		Rows->UnregisterBuffer(I);
	}
	TSet<int32> Reused;
	for (int32 I = 0; I < 37; ++I)
	{
		const int32 Row = Rows->RegisterBuffer();
		TestTrue(TEXT("Every returned even row is available once"), Row >= 0 && Row < 73 && Row % 2 == 0 && !Reused.Contains(Row));
		Reused.Add(Row);
	}
	TestEqual(TEXT("Out-of-range and duplicate returns were ignored"), Rows->RegisterBuffer(), 73);
	for (int32 I = 74; I < 140; ++I) Rows->RegisterBuffer();
	Rows->UnregisterBuffer(139);
	Rows->UnregisterBuffer(0);
	TestEqual(TEXT("Last page is reusable after growth"), Rows->RegisterBuffer(), 139);
	TestEqual(TEXT("Previously claimed row can be returned again"), Rows->RegisterBuffer(), 0);
	return true;
}
#endif
