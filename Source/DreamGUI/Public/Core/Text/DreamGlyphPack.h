// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/Text/DreamTextLayout.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DreamGlyphPack.generated.h"

class UDreamUIFontData_DistanceField;

/** A measured row of the corpus. Missing contains distinct Unicode values that shaped to .notdef. */
struct DREAMGUI_API FDreamGlyphSurvey
{
	FString Source;
	TArray<uint32> Missing;
	int32 Lines = 0;
	float Width = 0;
	float Height = 0;
	bool bOverflow = false;
};

struct DREAMGUI_API FDreamGlyphSample
{
	FString Source;
	FDreamTextLayoutInput Layout;
};

/** Game thread. One pack is for one language and one MTSDF family, including its fallback and real style faces. */
class DREAMGUI_API FDreamGlyphPack
{
public:
	/** Shape each complete sample. Bake the most frequently drawn fields first. Zero limit keeps every field. */
	static bool Bake(UDreamUIFontData_DistanceField* Font, const FString& Language, const TArray<FDreamGlyphSample>& Samples,
		int32 Limit, TArray<uint8>& Bytes, TArray<FDreamGlyphSurvey>& Survey, int32& Count);

	/** Reject incompatible or damaged packs before the first atlas insertion. Occupied and in-flight cells win. */
	static bool Install(UDreamUIFontData_DistanceField* Font, const FString& Language, const TArray<uint8>& Bytes, int32& Inserted);

private:
	static bool FaceSignature(UDreamUIFontData_DistanceField* Font, int32 FaceIndex, uint32& Signature);
};

UCLASS()
class DREAMGUI_API UDreamGlyphLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Load a staged pack under Content. An empty Language takes the current game language. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Text")
	static bool LoadGlyphPack(UDreamUIFontData_DistanceField* Font, const FString& RelativeFile, const FString& Language, int32& Inserted);

	/** Request a known string through the regular layout and worker budgets. Returns how many field requests missed. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Text")
	static int32 WarmText(UDreamUIFontData_DistanceField* Font, const FString& Text, const FString& Language, float FontSize = 24.f, bool bRichText = false);
};
