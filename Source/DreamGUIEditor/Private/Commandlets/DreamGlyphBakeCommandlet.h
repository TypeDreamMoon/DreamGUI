// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamGlyphBakeCommandlet.generated.h"

/** Pre-cook survey and MTSDF pack writer. See Docs/guides/text-production.md. */
UCLASS()
class UDreamGlyphBakeCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamGlyphBakeCommandlet();
	virtual int32 Main(const FString& Params) override;
};
