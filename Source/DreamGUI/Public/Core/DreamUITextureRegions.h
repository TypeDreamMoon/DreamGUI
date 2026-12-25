// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Dirty rows of one texture upload. The caller first applies the writes to its complete CPU
 * image in input order, then copies the emitted spans from that image. Spans are [First, End).
 * A sparse upload never walks a tall texture. Large, dense bursts may include a bounded
 * amount of unchanged data to avoid thousands of tiny RHI updates.
 */
class FDreamUITextureRegions
{
public:
	explicit FDreamUITextureRegions(TBitArray<>& InScratch, int32 InHeight)
		: Scratch(InScratch), Height(InHeight)
	{
	}

	void Add(int32 Row)
	{
		if (Row < 0 || Row >= Height) return;
		if (!bMany)
		{
			if (Sparse.Num() < InlineRows)
			{
				Sparse.AddUnique(Row);
				return;
			}
			Scratch.Init(false, Height);
			First = Last = Sparse[0];
			for (int32 Old : Sparse)
			{
				Scratch[Old] = true;
				First = FMath::Min(First, Old);
				Last = FMath::Max(Last, Old);
			}
			Unique = Sparse.Num();
			bMany = true;
		}
		if (!Scratch[Row])
		{
			Scratch[Row] = true;
			++Unique;
			First = FMath::Min(First, Row);
			Last = FMath::Max(Last, Row);
		}
	}

	template<typename TEmit>
	void Visit(int32 RowBytes, TEmit&& Emit)
	{
		if (bMany)
		{
			const int32 Span = Last + 1 - First;
			// Only include gaps if no more than a quarter of the span is clean, and
			// never send more than 256 KiB of extra bytes per command.
			if (Span - Unique <= Span / 4 && int64(Span - Unique) * RowBytes <= 256 * 1024)
			{
				Emit(First, Last + 1);
				return;
			}
		}
		else Sparse.Sort();

		int32 Begin = INDEX_NONE;
		int32 End = INDEX_NONE;
		auto Append = [&Begin, &End, &Emit](int32 Row)
		{
			if (Row != End)
			{
				if (Begin != INDEX_NONE) Emit(Begin, End);
				Begin = Row;
			}
			End = Row + 1;
		};
		if (bMany)
		{
			for (TConstSetBitIterator<> Bit(Scratch, First); Bit; ++Bit)
			{
				Append(Bit.GetIndex());
				if (Bit.GetIndex() == Last) break;
			}
		}
		else
		{
			for (int32 Row : Sparse) Append(Row);
		}
		if (Begin != INDEX_NONE) Emit(Begin, End);
	}

private:
	static constexpr int32 InlineRows = 16;
	TBitArray<>& Scratch;
	int32 Height;
	TArray<int32, TInlineAllocator<InlineRows>> Sparse;
	int32 Unique = 0;
	int32 First = 0;
	int32 Last = 0;
	bool bMany = false;
};
