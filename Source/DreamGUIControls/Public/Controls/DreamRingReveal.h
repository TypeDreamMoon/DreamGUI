// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamRingMenu;

/**
 * Optional, caller-clocked sector reveal. Animate 0 to 1 to open, 1 to 0 to
 * close. FirstIndex opens first and closes last. Use a separate hit gate on
 * the containing panel during the animation. Does not change focus or selection.
 */
struct DREAMGUICONTROLS_API FDreamRingReveal
{
	static float Sample(int32 Index, int32 Count, float Phase, int32 FirstIndex = 0, float Stagger = .52f);

	/** Owns render opacity and render scale on the built-in wedges, returning both to one at full reveal. */
	static void Apply(UDreamRingMenu& Menu, float Phase, int32 FirstIndex = 0, float Stagger = .52f);
};
