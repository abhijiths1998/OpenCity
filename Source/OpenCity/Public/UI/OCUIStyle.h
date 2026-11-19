#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/CoreStyle.h"

/** The look of OpenCity's UI (M9): dark sea-glass panels, terracotta accent, cream text. Original design. */
namespace OCUI
{
	inline const FLinearColor Panel(0.012f, 0.02f, 0.028f, 0.78f);
	inline const FLinearColor PanelLight(0.03f, 0.045f, 0.06f, 0.9f);
	inline const FLinearColor Accent(0.85f, 0.33f, 0.14f, 1.f);       // terracotta
	inline const FLinearColor AccentDim(0.45f, 0.17f, 0.07f, 1.f);
	inline const FLinearColor Text(0.96f, 0.91f, 0.80f, 1.f);         // cream
	inline const FLinearColor TextDim(0.62f, 0.60f, 0.55f, 1.f);
	inline const FLinearColor Good(0.45f, 0.78f, 0.45f, 1.f);
	inline const FLinearColor Bad(0.86f, 0.22f, 0.18f, 1.f);
	inline const FLinearColor Gold(1.0f, 0.68f, 0.18f, 1.f);
	inline const FLinearColor Road(0.55f, 0.55f, 0.52f, 0.9f);
	inline const FLinearColor RoadClosed(0.5f, 0.15f, 0.12f, 0.7f);
	inline const FLinearColor Sea(0.02f, 0.07f, 0.11f, 0.85f);

	inline FSlateFontInfo Font(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}
}
