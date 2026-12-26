// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Core/Text/DreamGlyphPack.h"
#include "Core/DreamUIFontData_DistanceField.h"
#include "HAL/FileManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#if WITH_FREETYPE
#include <ft2build.h>
#include FT_FREETYPE_H
#endif

namespace DreamGlyphPackPrivate
{
	constexpr uint32 Version = 0x44475001;
	constexpr int32 MaxBytes = 256 * 1024 * 1024;
	constexpr int32 MaxSide = 2048;

	uint32 LanguageId(const FString& Value)
	{
		const FString Language = Value.IsEmpty() ? FInternationalization::Get().GetCurrentLanguage()->GetName() : Value;
		return FCrc::StrCrc32(*Language.ToLower());
	}

	struct FEntry
	{
		FDreamUIGlyphKey Key;
		uint32 FaceCrc = 0;
		int32 Width = 0, Height = 0;
		float Left = 0, Top = 0, Advance = 0;
		int32 Offset = 0;

		int32 Size() const { return Width * Height * 4; }
		bool IsValid() const
		{
			return Key.GlyphIndex != 0 && Width >= 0 && Height >= 0 && Width <= MaxSide && Height <= MaxSide
				&& FMath::IsFinite(Left) && FMath::IsFinite(Top) && FMath::IsFinite(Advance);
		}
		void Serialize(FArchive& Ar)
		{
			Ar << Key.FaceIndex << Key.GlyphIndex << FaceCrc << Width << Height << Left << Top << Advance;
		}
	};
}

bool FDreamGlyphPack::FaceSignature(UDreamUIFontData_DistanceField* Font, int32 FaceIndex, uint32& Signature)
{
#if WITH_FREETYPE
	UDreamUIFontData_FreeTypeRender* Family = Font;
	if (FaceIndex < 0 || FaceIndex >= Family->GetFaceCount() + 3) return false;
	auto* Face = Family->GetFreeTypeFace(FaceIndex);
	auto* Owner = Family->GetFaceOwner(FaceIndex);
	if (!Face || !Owner) return false;
	const auto Bytes = Owner->GetOrCreateSharedFaceBytes();
	if (!Bytes.IsValid() || Bytes->IsEmpty()) return false;
	const uint32 Index = static_cast<uint32>(Face->face_index);
	Signature = FCrc::MemCrc32(Bytes->GetData(), Bytes->Num(), Index);
	return true;
#else
	return false;
#endif
}

bool FDreamGlyphPack::Bake(UDreamUIFontData_DistanceField* Font, const FString& Language, const TArray<FDreamGlyphSample>& Samples,
	int32 Limit, TArray<uint8>& Bytes, TArray<FDreamGlyphSurvey>& Survey, int32& Count)
{
	using namespace DreamGlyphPackPrivate;
	check(IsInGameThread());
	Bytes.Reset();
	Survey.Reset();
	Count = 0;
	UDreamUIFontData_FreeTypeRender* Family = Font;
	if (!IsValid(Font) || Samples.IsEmpty() || Limit < 0) return false;
	Family->InitFont();
	float Em, Spread, Bold;
	if (!Family->GetAsyncRasterParams(0, false, Em, Spread, Bold)) return false;

	TMap<FDreamUIGlyphKey, int32> Frequency;
	for (const FDreamGlyphSample& Sample : Samples)
	{
		auto Input = Sample.Layout;
		Input.Font = Font;
		if (Input.Language.IsEmpty()) Input.Language = Language;
		FDreamTextDisplayList List;
		{
			TGuardValue<bool> SurveyOnly(Family->bMeasuringGlyphPack, true);
			FDreamTextLayoutEngine::Layout(Input, List);
		}
		auto& Row = Survey.AddDefaulted_GetRef();
		Row.Source = Sample.Source;
		Row.Lines = List.LineBoxes.Num();
		if (Input.bVerticalText)
		{
			Row.Width = List.TextBlockBox.GetWidth();
			for (const auto& Box : List.LineBoxes) Row.Height = FMath::Max(Row.Height, Box.GetHeight());
		}
		else
		{
			Row.Height = List.TextBlockBox.GetHeight();
			for (const auto& Box : List.LineBoxes) Row.Width = FMath::Max(Row.Width, Box.GetWidth());
		}
		Row.bOverflow = List.bTruncated || (Input.Width > 0 && Row.Width > Input.Width + 0.01f)
			|| (Input.Height > 0 && Row.Height > Input.Height + 0.01f);
		auto Collect = [&Frequency](const FDreamUICharData& Data)
		{
			if (!Data.bColor && Data.GlyphIndex) ++Frequency.FindOrAdd(FDreamUIGlyphKey(Data.FaceIndex, Data.GlyphIndex));
		};
		for (const auto& Item : List.Items)
		{
			if (Item.Kind != EDreamTextItemKind::Glyph) continue;
			if (!Item.Glyph.GlyphIndex && Item.Codepoint) Row.Missing.AddUnique(Item.Codepoint);
			Collect(Item.Glyph);
			if (Item.Style.bUnderline) Collect(Item.UnderlineGlyph);
			if (Item.Style.bStrikethrough) Collect(Item.StrikethroughGlyph);
		}
	}

	TArray<FDreamUIGlyphKey> Keys;
	Frequency.GetKeys(Keys);
	Keys.Sort([&Frequency](const FDreamUIGlyphKey& A, const FDreamUIGlyphKey& B)
	{
		const int32 Delta = Frequency[A] - Frequency[B];
		if (Delta) return Delta > 0;
		return A.FaceIndex != B.FaceIndex ? A.FaceIndex < B.FaceIndex : A.GlyphIndex < B.GlyphIndex;
	});

	TArray<uint8> Packed;
	FMemoryWriter Writer(Packed);
	uint32 Format = Version, Culture = LanguageId(Language), Checksum = 0;
	int32 Total = Limit > 0 ? FMath::Min(Limit, Keys.Num()) : Keys.Num();
	Writer << Format << Culture << Em << Spread << Total;
	TMap<int32, uint32> Signatures;
	for (int32 Index = 0; Index < Total; ++Index)
	{
		FEntry Entry;
		Entry.Key = Keys[Index];
		const int32 Face = Entry.Key.FaceIndex;
		if (!Signatures.Contains(Face) && !FaceSignature(Font, Face, Signatures.Add(Face))) return false;
		Entry.FaceCrc = Signatures[Face];
		UDreamUIFontData_FreeTypeRender::FGlyphBitmap Bitmap{};
		if (!Family->RenderGlyph(Entry.Key, Em, false, Bitmap) || Bitmap.pixelSize != 4) return false;
		Entry.Width = static_cast<int32>(Bitmap.width);
		Entry.Height = static_cast<int32>(Bitmap.height);
		Entry.Left = Bitmap.hOffset;
		Entry.Top = Bitmap.vOffset;
		Entry.Advance = Bitmap.hAdvance;
		if (!Entry.IsValid() || Entry.Size() != Bitmap.buffer.Num() || Writer.Tell() + Entry.Size() + 36 > MaxBytes) return false;
		Entry.Serialize(Writer);
		if (Entry.Size()) Writer.Serialize(Bitmap.buffer.GetData(), Entry.Size());
	}
	Checksum = FCrc::MemCrc32(Packed.GetData(), Packed.Num());
	Writer << Checksum;
	if (Writer.IsError()) return false;
	Bytes = MoveTemp(Packed);
	Count = Total;
	return true;
}

bool FDreamGlyphPack::Install(UDreamUIFontData_DistanceField* Font, const FString& Language, const TArray<uint8>& Bytes, int32& Inserted)
{
	using namespace DreamGlyphPackPrivate;
	check(IsInGameThread());
	Inserted = 0;
	if (!IsValid(Font) || Bytes.Num() < 24 || Bytes.Num() > MaxBytes) return false;
	const int32 End = Bytes.Num() - 4;
	uint32 Format = 0, Culture = 0, Checksum = 0;
	FMemoryReader Reader(Bytes);
	Reader.Seek(End);
	Reader << Checksum;
	if (Checksum != FCrc::MemCrc32(Bytes.GetData(), End)) return false;
	Reader.Seek(0);
	int32 Count = 0;
	float SavedEm = 0, SavedSpread = 0, Em, Spread, Bold;
	Reader << Format << Culture << SavedEm << SavedSpread << Count;
	if (Format != Version || Culture != LanguageId(Language) || Count < 0 || Count > (End - 20) / 32) return false;
	UDreamUIFontData_FreeTypeRender* Family = Font;
	Family->InitFont();
	Family->SynchronizeFaceDependencies();
	if (!Family->GetAsyncRasterParams(0, false, Em, Spread, Bold) || SavedEm != Em || SavedSpread != Spread) return false;
	TMap<int32, uint32> Signatures;
	TArray<FEntry> Entries;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (Reader.Tell() + 32 > End) return false;
		FEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.Serialize(Reader);
		if (!Entry.IsValid() || Reader.IsError() || Reader.Tell() + Entry.Size() > End) return false;
		const int32 Face = Entry.Key.FaceIndex;
		if (!Signatures.Contains(Face) && !FaceSignature(Font, Face, Signatures.Add(Face))) return false;
		if (Signatures[Face] != Entry.FaceCrc) return false;
		Entry.Offset = static_cast<int32>(Reader.Tell());
		Reader.Seek(Reader.Tell() + Entry.Size());
	}
	if (Reader.Tell() != End) return false;
	for (const FEntry& Entry : Entries)
	{
		FDreamUICharData Data;
		UDreamUIFontData_FreeTypeRender::FAsyncGlyphRequest Request;
		Request.Glyph = Entry.Key;
		if (Family->PendingAsyncGlyphs.Contains(Request) || Family->GetCharDataFromCache(Entry.Key, Em, false, Data)) continue;
		UDreamUIFontData_FreeTypeRender::FGlyphBitmap Bitmap{};
		Bitmap.width = Entry.Width;
		Bitmap.height = Entry.Height;
		Bitmap.hOffset = Entry.Left;
		Bitmap.vOffset = Entry.Top;
		Bitmap.hAdvance = Entry.Advance;
		Bitmap.pixelSize = 4;
		Bitmap.buffer.Append(Bytes.GetData() + Entry.Offset, Entry.Size());
		if (!Family->InsertGlyphBitmap(Bitmap, Data)) return false;
		Family->AddCharDataToCache(Entry.Key, Em, false, Data);
		++Family->BakedGlyphs;
		++Inserted;
	}
	return true;
}

bool UDreamGlyphLibrary::LoadGlyphPack(UDreamUIFontData_DistanceField* Font, const FString& RelativeFile, const FString& Language, int32& Inserted)
{
	Inserted = 0;
	if (!FPaths::IsRelative(RelativeFile)) return false;
	const FString Content = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir());
	const FString Path = FPaths::ConvertRelativePathToFull(Content, RelativeFile);
	if (!FPaths::IsUnderDirectory(Path, Content) || IFileManager::Get().FileSize(*Path) > DreamGlyphPackPrivate::MaxBytes) return false;
	TArray<uint8> Data;
	return FFileHelper::LoadFileToArray(Data, *Path) && FDreamGlyphPack::Install(Font, Language, Data, Inserted);
}

int32 UDreamGlyphLibrary::WarmText(UDreamUIFontData_DistanceField* Font, const FString& Text, const FString& Language, float FontSize, bool bRichText)
{
	check(IsInGameThread());
	if (!IsValid(Font) || !FMath::IsFinite(FontSize) || FontSize <= 0 || Text.IsEmpty()) return 0;
	Font->InitFont();
	FDreamTextLayoutInput Input;
	Input.Font = Font;
	Input.Content = Text;
	Input.Language = Language;
	Input.FontSize = FontSize;
	Input.bAllowLigatures = true;
	Input.bRichText = bRichText;
	FDreamUIFontMemoryInfo Before, After;
	Font->GetMemoryInfo(Before);
	FDreamTextDisplayList List;
	FDreamTextLayoutEngine::Layout(Input, List);
	Font->GetMemoryInfo(After);
	return static_cast<int32>(After.FieldMisses - Before.FieldMisses);
}
