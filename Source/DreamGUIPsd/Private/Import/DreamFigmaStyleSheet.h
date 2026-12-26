// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamPsdMessages;

namespace DreamFigmaStyleSheet
{
	/** Create a standalone, sparse control sheet only for a validated selection. Never replace an existing package. */
	bool Export(const FString& Json, const FString& PackageName, bool bDryRun, bool bSave, bool bIncludeHidden, FDreamPsdMessages& Messages);
}
