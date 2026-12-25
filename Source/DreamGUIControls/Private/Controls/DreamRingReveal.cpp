// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Controls/DreamRingReveal.h"

#include "Controls/DreamRingMenu.h"
#include "Core/Components/DreamWidget.h"

float FDreamRingReveal::Sample(int32 Index, int32 Count, float Phase, int32 FirstIndex, float Stagger)
{
	if (Index < 0 || Index >= Count || !FMath::IsFinite(Phase) || !FMath::IsFinite(Stagger)) return 0.f;
	if (Phase >= 1.f) return 1.f;
	if (Phase <= 0.f) return 0.f;
	const int32 Head = FMath::Clamp(FirstIndex, 0, Count-1);
	const int32 Rank = Index >= Head ? Index-Head : Count-Head+Index;
	const float Spread = Count == 1 ? 0.f : FMath::Clamp(Stagger, 0.f, .95f);
	const float Delay = Spread * float(Rank) / FMath::Max(1, Count-1);
	return FMath::SmoothStep(0.f, 1.f, (Phase-Delay)/(1.f-Spread));
}

void FDreamRingReveal::Apply(UDreamRingMenu& Menu, float Phase, int32 FirstIndex, float Stagger)
{
	const int32 Count = Menu.WedgeNodes.Num();
	for (int32 I = 0; I < Count; ++I)
	{
		if (UDreamWidget* Wedge = Menu.GetWedgeWidget(I))
		{
			const float Amount = Sample(I, Count, Phase, FirstIndex, Stagger);
			const double Scale = FMath::Lerp(.085, 1., double(Amount));
			Wedge->SetRenderScale(FVector(1., Scale, Scale));
			Wedge->SetRenderOpacity(Amount);
		}
	}
}
