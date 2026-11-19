#pragma once

#include "CoreMinimal.h"

/**
 * Hit points for anything that can be hurt and heal (the player, combatants). Pure, unit-tested
 * (OpenCity.Core.Combat.Health). Regeneration starts RegenDelay seconds after the last hit and
 * only refills up to a cap, so cover helps but never fully heals.
 */
struct FOCHealth
{
	float Max = 100.f;
	float Current = 100.f;
	double LastDamageTime = -1.0e9;

	void Reset(float InMax)
	{
		Max = FMath::Max(1.f, InMax);
		Current = Max;
		LastDamageTime = -1.0e9;
	}

	bool IsDead() const { return Current <= 0.f; }
	float Fraction() const { return Current / Max; }

	/** Take damage; returns how much was actually lost (0 when already dead). */
	float Apply(float Amount, double Now)
	{
		if (IsDead() || Amount <= 0.f) return 0.f;
		const float Lost = FMath::Min(Current, Amount);
		Current -= Lost;
		LastDamageTime = Now;
		return Lost;
	}

	void Heal(float Amount)
	{
		if (!IsDead() && Amount > 0.f)
		{
			Current = FMath::Min(Max, Current + Amount);
		}
	}

	/** Refill PerSecond up to Max * CapFraction once Delay seconds have passed without damage. */
	void Regen(float Dt, double Now, float Delay, float PerSecond, float CapFraction)
	{
		if (IsDead() || Now - LastDamageTime < Delay) return;
		const float Cap = Max * FMath::Clamp(CapFraction, 0.f, 1.f);
		if (Current < Cap)
		{
			Current = FMath::Min(Cap, Current + PerSecond * FMath::Max(Dt, 0.f));
		}
	}
};
