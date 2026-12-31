// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "Materials/Material.h"
#include "Materials/MaterialExpressionScalarParameter.h"

namespace DreamUIMaterialSlotsTestLocal
{
	inline UMaterial* MakeScalarMaterial(FName ParameterName)
	{
		UMaterial* Material = NewObject<UMaterial>(GetTransientPackage(), NAME_None, RF_Transient);
		UMaterialExpressionScalarParameter* Scalar = NewObject<UMaterialExpressionScalarParameter>(Material);
		Scalar->ParameterName = ParameterName;
		Scalar->DefaultValue = 0.25f;
		Material->GetExpressionCollection().AddExpression(Scalar);
		Material->UpdateCachedExpressionData();
		return Material;
	}
}
