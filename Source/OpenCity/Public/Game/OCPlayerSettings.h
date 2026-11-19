#pragma once

#include "CoreMinimal.h"

/**
 * Player options that aren't graphics (M9): look sensitivity, invert Y, master volume. Kept in
 * GameUserSettings.ini next to the engine's video settings. Read by the look handlers every call.
 */
namespace OCSettings
{
	struct FValues
	{
		float LookSensitivity = 1.f;   // 0.25 .. 3
		bool bInvertY = false;
		float Volume = 1.f;            // 0 .. 1
	};

	OPENCITY_API const FValues& Get();
	OPENCITY_API void Set(const FValues& In);
	/** Apply what isn't read live (volume). */
	OPENCITY_API void Apply();

	/** Look input after sensitivity and invert. */
	inline FVector2D Look(const FVector2D& Raw)
	{
		const FValues& V = Get();
		return FVector2D(Raw.X * V.LookSensitivity, Raw.Y * V.LookSensitivity * (V.bInvertY ? -1.f : 1.f));
	}
}
