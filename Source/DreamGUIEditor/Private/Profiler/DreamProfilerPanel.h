// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "Templates/SharedPointer.h"
class SWidget;
#endif

namespace DreamProfilerPanel
{
	void Start();
	void Stop();
	void Open();
#if WITH_DEV_AUTOMATION_TESTS
	struct FCaptureWidgets
	{
		TSharedRef<SWidget> Panel;
		TSharedRef<SWidget> Timeline;
		TSharedRef<SWidget> Table;
		TSharedRef<SWidget> Heatmap;
	};
	FCaptureWidgets CaptureWidgets(bool bBatches);
#endif
}
