#pragma once

#include "CoreMinimal.h"

/** What an armed NPC does this AI step. */
enum class EOCCombatAction : uint8
{
	Idle,      // not interested in the player
	Approach,  // close the distance (or go looking when the player is out of sight)
	Hold,      // stay and shoot
	Retreat,   // too close: back off
	Arrest,    // police at heat 1: walk up and cuff
};

struct FOCCombatBrainParams
{
	double EngageRangeCm = 4500.0;     // shoots only within this
	double PreferredMinCm = 700.0;     // backs off when closer
	double PreferredMaxCm = 2200.0;    // closes in when further
	double ArrestRangeCm = 250.0;
	double ReactionSeconds = 1.2;      // from first seeing the player to the first shot
	double FireIntervalSeconds = 1.1;
};

struct FOCCombatPerception
{
	double DistanceCm = 0.0;
	bool bLineOfSight = false;
	bool bHostile = false;     // shoot on sight
	bool bArrestOnly = false;  // police, wanted level 1: no shooting, try to arrest
	double Now = 0.0;
};

/**
 * Pure decision logic for combatants (gang members, police), unit-tested headless
 * (OpenCity.Core.Combat.Brain). AOCCombatant feeds it what it perceives at AI rate and
 * carries out the action; the brain owns reaction time and fire pacing.
 */
struct FOCCombatBrain
{
	double FirstSeen = -1.0;
	double NextShot = 0.0;

	EOCCombatAction Decide(const FOCCombatPerception& P, const FOCCombatBrainParams& Params, bool& bOutFire)
	{
		bOutFire = false;
		if (!P.bHostile && !P.bArrestOnly)
		{
			FirstSeen = -1.0;
			return EOCCombatAction::Idle;
		}
		if (P.bArrestOnly)
		{
			FirstSeen = -1.0;
			return P.DistanceCm <= Params.ArrestRangeCm && P.bLineOfSight ? EOCCombatAction::Arrest : EOCCombatAction::Approach;
		}
		if (!P.bLineOfSight)
		{
			FirstSeen = -1.0;
			return EOCCombatAction::Approach;
		}
		if (FirstSeen < 0.0)
		{
			FirstSeen = P.Now;
		}
		if (P.DistanceCm <= Params.EngageRangeCm && P.Now - FirstSeen >= Params.ReactionSeconds && P.Now >= NextShot)
		{
			bOutFire = true;
			NextShot = P.Now + Params.FireIntervalSeconds;
		}
		if (P.DistanceCm > Params.PreferredMaxCm) return EOCCombatAction::Approach;
		if (P.DistanceCm < Params.PreferredMinCm) return EOCCombatAction::Retreat;
		return EOCCombatAction::Hold;
	}

	/** Chance a shot hits: worse with distance and a fast target, better the longer it has aimed. */
	static float HitChance(double DistanceCm, double TargetSpeedCmS, double SecondsAimed)
	{
		const double C = 0.55 - DistanceCm / 9000.0 - TargetSpeedCmS / 3000.0 + FMath::Min(SecondsAimed, 4.0) * 0.04;
		return (float)FMath::Clamp(C, 0.05, 0.9);
	}
};
