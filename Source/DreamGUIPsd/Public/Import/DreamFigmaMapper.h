// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "Import/DreamPsdMapper.h"

namespace DreamFigmaMapper
{
	/** Map an offline DreamGUI.Figma/1 selection export without making any packages or files. */
	DREAMGUIPSD_API bool Map(const FString& InJson, const FDreamPsdMapOptions& InOptions, FDreamPsdMapResult& OutResult);
}
