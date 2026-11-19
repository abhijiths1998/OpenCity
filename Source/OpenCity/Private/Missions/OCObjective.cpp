#include "Missions/OCObjective.h"

#include "Combat/OCCombatSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Events/OCEventSubsystem.h"
#include "Game/OCGameFlowSubsystem.h"
#include "Missions/OCMissionSubsystem.h"
#include "OCLog.h"
#include "Progression/OCProgressionSubsystem.h"
#include "Vehicles/OCAutopilotComponent.h"
#include "Vehicles/OCVehicle.h"
#include "Wanted/OCWantedSubsystem.h"
#include "World/OCWorldStateSubsystem.h"

// ---- Base ------------------------------------------------------------------------------------

void UOCObjective::Activate()
{
	if (State == EOCObjectiveState::Inactive)
	{
		State = EOCObjectiveState::Active;
		ActiveSeconds = 0.f;
		FailReason.Reset();
	}
}

void UOCObjective::Succeed()
{
	if (State == EOCObjectiveState::Active)
	{
		State = EOCObjectiveState::Succeeded;
	}
}

void UOCObjective::Fail()
{
	if (State == EOCObjectiveState::Active)
	{
		State = EOCObjectiveState::Failed;
	}
}

void UOCObjective::Reset()
{
	State = EOCObjectiveState::Inactive;
	ActiveSeconds = 0.f;
	FailReason.Reset();
	WavesSpawned = 0;
	bHostilesPending = false;
	ResetProgress();
}

void UOCObjective::Start(const FOCObjectiveContext& Ctx)
{
	UWorld* World = Ctx.World;
	if (!World)
	{
		return;
	}
	if (!Lines.IsEmpty())
	{
		if (UOCGameFlowSubsystem* Flow = World->GetSubsystem<UOCGameFlowSubsystem>())
		{
			Flow->ShowLines(Lines);
		}
	}
	if (SetHourOnStart >= 0.f)
	{
		if (UOCWorldStateSubsystem* WorldState = World->GetSubsystem<UOCWorldStateSubsystem>())
		{
			WorldState->SetTimeOfDay(SetHourOnStart);
		}
	}
	if (SetHeatOnStart >= 0)
	{
		if (UOCWantedSubsystem* Wanted = World->GetSubsystem<UOCWantedSubsystem>())
		{
			Wanted->ForceHeatLevel(SetHeatOnStart, Ctx.PlayerLocation);
		}
	}
	if (Ctx.Mission && !PlayerVehicle.IsEmpty() && !Ctx.bPlayerInVehicle)
	{
		Ctx.Mission->SpawnPlayerVehicle(PlayerVehicle, Ctx.PlayerLocation);
	}
	if (Ctx.Mission)
	{
		for (const FOCMissionCharacter& C : Characters)
		{
			Ctx.Mission->SpawnCharacter(C, Group, Ctx.PlayerLocation);
		}
	}
	bHostilesPending = HostileCount > 0;
	TopUpWaves(Ctx);
}

int32 UOCObjective::HostilesAlive(const FOCObjectiveContext& Ctx) const
{
	const UOCCombatSubsystem* Combat = Ctx.World ? Ctx.World->GetSubsystem<UOCCombatSubsystem>() : nullptr;
	return Combat ? Combat->CountAlive(Group) : 0;
}

bool UOCObjective::TopUpWaves(const FOCObjectiveContext& Ctx)
{
	if (HostileCount <= 0)
	{
		return false;
	}
	UOCCombatSubsystem* Combat = Ctx.World ? Ctx.World->GetSubsystem<UOCCombatSubsystem>() : nullptr;
	if (!Combat)
	{
		return false;
	}
	if ((bHostilesPending || HostilesAlive(Ctx) == 0) && WavesSpawned < HostileWaves)
	{
		const FVector At = HostileSpawnAt.IsNearlyZero() ? Ctx.PlayerLocation : HostileSpawnAt;
		// Ground may not be streamed in yet: keep trying until someone appears.
		if (Combat->SpawnGroup(Group, HostileFaction, At, HostileCount, HostileSpawnRadiusCm, HostileName) > 0)
		{
			++WavesSpawned;
			bHostilesPending = false;
			if (Ctx.Mission)
			{
				Ctx.Mission->NoteGroup(Group);
			}
		}
	}
	return WavesSpawned < HostileWaves || bHostilesPending;
}

EOCObjectiveResult UOCObjective::Advance(float DeltaSeconds, const FOCObjectiveContext& Ctx)
{
	if (!IsActive())
	{
		return EOCObjectiveResult::None;
	}
	ActiveSeconds += FMath::Max(DeltaSeconds, 0.f);
	StepSeconds = FMath::Max(DeltaSeconds, 0.f);

	EOCObjectiveResult Result = Evaluate(Ctx);
	if (Result != EOCObjectiveResult::Succeed)
	{
		if (FailAtHeatLevel > 0 && Ctx.HeatLevel >= FailAtHeatLevel)
		{
			Result = EOCObjectiveResult::Fail;
			FailReason = FString::Printf(TEXT("drew police attention (heat %d)"), Ctx.HeatLevel);
		}
		else if (TimeLimitSeconds > 0.f && ActiveSeconds > TimeLimitSeconds)
		{
			Result = EOCObjectiveResult::Fail;
			FailReason = FString::Printf(TEXT("out of time (%.0f s)"), TimeLimitSeconds);
		}
	}
	if (Result == EOCObjectiveResult::Succeed) Succeed();
	else if (Result == EOCObjectiveResult::Fail) Fail();
	return Result;
}

// ---- Reach -----------------------------------------------------------------------------------

EOCObjectiveResult UOCObjectiveReach::Evaluate(const FOCObjectiveContext& Ctx)
{
	if (!Ctx.bHasPlayer)
	{
		return EOCObjectiveResult::None;
	}
	const bool bNear = FVector::DistSquared2D(Ctx.PlayerLocation, Location) <= FMath::Square(RadiusCm)
		&& FMath::Abs(Ctx.PlayerLocation.Z - Location.Z) <= HeightToleranceCm;
	if (!bNear || (bOnFoot && Ctx.bPlayerInVehicle) || (bInVehicle && !Ctx.bPlayerInVehicle))
	{
		return EOCObjectiveResult::None;
	}
	if (bBringAllies && Ctx.Mission && !Ctx.Mission->AlliesNear(Ctx.PlayerLocation, 1500.f))
	{
		return EOCObjectiveResult::None;
	}
	return EOCObjectiveResult::Succeed;
}

// ---- Eliminate -------------------------------------------------------------------------------

void UOCObjectiveEliminate::OnEvent(const FOCEvent& Ev)
{
	if (!IsActive() || HostileCount > 0 || Ev.Tag != OCEventTags::Murder() || !UOCEventSubsystem::IsPlayerInstigated(Ev.Instigator.Get()))
	{
		return;
	}
	if (RadiusCm > 0.f && FVector::DistSquared2D(Ev.Location, Location) > FMath::Square(RadiusCm))
	{
		return;
	}
	++Kills;
}

EOCObjectiveResult UOCObjectiveEliminate::Evaluate(const FOCObjectiveContext& Ctx)
{
	if (HostileCount > 0)
	{
		if (!Ctx.World)
		{
			return EOCObjectiveResult::None;
		}
		const bool bMoreToCome = TopUpWaves(Ctx);
		return (!bMoreToCome && HostilesAlive(Ctx) == 0) ? EOCObjectiveResult::Succeed : EOCObjectiveResult::None;
	}
	return Kills >= KillCount ? EOCObjectiveResult::Succeed : EOCObjectiveResult::None;
}

// ---- Survive ---------------------------------------------------------------------------------

EOCObjectiveResult UOCObjectiveSurvive::Evaluate(const FOCObjectiveContext& Ctx)
{
	if (StayWithinCm > 0.f && Ctx.bHasPlayer && FVector::DistSquared2D(Ctx.PlayerLocation, Location) > FMath::Square(StayWithinCm))
	{
		FailReason = TEXT("left the place you had to hold");
		return EOCObjectiveResult::Fail;
	}
	if (HostileCount > 0 && WavesSpawned < HostileWaves)
	{
		TopUpWaves(Ctx);
	}
	return ActiveSeconds >= DurationSeconds ? EOCObjectiveResult::Succeed : EOCObjectiveResult::None;
}

// ---- Lose heat -------------------------------------------------------------------------------

EOCObjectiveResult UOCObjectiveLoseHeat::Evaluate(const FOCObjectiveContext& Ctx)
{
	return Ctx.HeatLevel == 0 ? EOCObjectiveResult::Succeed : EOCObjectiveResult::None;
}

// ---- Chase / tail ----------------------------------------------------------------------------

void UOCObjectiveChase::Start(const FOCObjectiveContext& Ctx)
{
	Super::Start(Ctx);
	SpawnTarget(Ctx);
}

void UOCObjectiveChase::SpawnTarget(const FOCObjectiveContext& Ctx)
{
	if (!Ctx.Mission)
	{
		return;
	}
	AOCVehicle* Car = Ctx.Mission->SpawnMissionVehicle(VehicleName, TargetStart, TargetEnd);
	if (!Car)
	{
		return;
	}
	Target = Car;
	UOCAutopilotComponent* Pilot = NewObject<UOCAutopilotComponent>(Car);
	Pilot->RegisterComponent();
	Pilot->DriveTo(TargetEnd, TargetSpeedKmh);
}

void UOCObjectiveChase::End(const FOCObjectiveContext& Ctx)
{
	if (AOCVehicle* Car = Target.Get())
	{
		if (UOCAutopilotComponent* Pilot = Car->FindComponentByClass<UOCAutopilotComponent>())
		{
			Pilot->Stop();
		}
	}
}

FVector UOCObjectiveChase::GetWaypoint() const
{
	const AOCVehicle* Car = Target.Get();
	return Car ? Car->GetActorLocation() : TargetEnd;
}

EOCObjectiveResult UOCObjectiveChase::Evaluate(const FOCObjectiveContext& Ctx)
{
	if (!Ctx.World)
	{
		return EOCObjectiveResult::None;
	}
	AOCVehicle* Car = Target.Get();
	if (!Car)
	{
		// The car never made it onto the road (no ground there yet): try again, once a second.
		RetryIn -= StepSeconds;
		if (Ctx.Mission && RetryIn <= 0.f)
		{
			RetryIn = 1.f;
			SpawnTarget(Ctx);
		}
		return EOCObjectiveResult::None;
	}
	const UOCAutopilotComponent* Pilot = Car->FindComponentByClass<UOCAutopilotComponent>();
	const double Dist = FVector::Dist(Car->GetActorLocation(), Ctx.PlayerLocation);

	if (!bTail)
	{
		if (Car->IsWrecked() && ActiveSeconds > 1.f)
		{
			return EOCObjectiveResult::Succeed;
		}
		CloseFor = Dist < CatchCm ? CloseFor + StepSeconds : 0.f;
		if (CloseFor >= CatchSeconds)
		{
			return EOCObjectiveResult::Succeed;
		}
		if (Pilot && Pilot->HasArrived())
		{
			FailReason = TEXT("he got away");
			return EOCObjectiveResult::Fail;
		}
	}
	else
	{
		if (Car->IsWrecked())
		{
			FailReason = TEXT("the van was stopped, not followed");
			return EOCObjectiveResult::Fail;
		}
		CloseFor = Dist < TooCloseCm ? CloseFor + StepSeconds : FMath::Max(0.f, CloseFor - StepSeconds);
		if (CloseFor >= SpottedSeconds)
		{
			FailReason = TEXT("spotted: too close");
			return EOCObjectiveResult::Fail;
		}
		if (Pilot && Pilot->HasArrived())
		{
			return EOCObjectiveResult::Succeed;
		}
	}
	FarFor = Dist > LoseCm ? FarFor + StepSeconds : 0.f;
	if (FarFor >= LoseSeconds)
	{
		FailReason = TEXT("lost him");
		return EOCObjectiveResult::Fail;
	}
	return EOCObjectiveResult::None;
}

// ---- Escape a pursuer ------------------------------------------------------------------------

void UOCObjectiveEscape::Start(const FOCObjectiveContext& Ctx)
{
	Super::Start(Ctx);
	SpawnPursuer(Ctx);
}

void UOCObjectiveEscape::SpawnPursuer(const FOCObjectiveContext& Ctx)
{
	if (!Ctx.Mission)
	{
		return;
	}
	const FVector From = PursuerStart.IsNearlyZero() ? Ctx.PlayerLocation - FVector(6000.0, 0.0, 0.0) : PursuerStart;
	if (AOCVehicle* Car = Ctx.Mission->SpawnMissionVehicle(VehicleName, From, Ctx.PlayerLocation))
	{
		Pursuer = Car;
		UOCAutopilotComponent* Pilot = NewObject<UOCAutopilotComponent>(Car);
		Pilot->RegisterComponent();
		Pilot->DriveTo(Ctx.PlayerLocation, PursuerSpeedKmh);
	}
}

void UOCObjectiveEscape::End(const FOCObjectiveContext& Ctx)
{
	if (AOCVehicle* Car = Pursuer.Get())
	{
		if (UOCAutopilotComponent* Pilot = Car->FindComponentByClass<UOCAutopilotComponent>())
		{
			Pilot->Stop();
		}
	}
}

EOCObjectiveResult UOCObjectiveEscape::Evaluate(const FOCObjectiveContext& Ctx)
{
	AOCVehicle* Car = Pursuer.Get();
	if (!Car)
	{
		RerouteIn -= StepSeconds;
		if (Ctx.Mission && ActiveSeconds < 10.f && RerouteIn <= 0.f)
		{
			RerouteIn = 1.f;
			SpawnPursuer(Ctx);
		}
		return Ctx.World && ActiveSeconds >= 10.f ? EOCObjectiveResult::Succeed : EOCObjectiveResult::None;
	}
	if (Car->IsWrecked())
	{
		return EOCObjectiveResult::Succeed;
	}
	// The hunter re-plans toward where the player is now every few seconds.
	RerouteIn -= StepSeconds;
	if (RerouteIn <= 0.f)
	{
		RerouteIn = 4.f;
		if (UOCAutopilotComponent* Pilot = Car->FindComponentByClass<UOCAutopilotComponent>())
		{
			Pilot->DriveTo(Ctx.PlayerLocation, PursuerSpeedKmh);
		}
	}
	AwayFor = FVector::Dist(Car->GetActorLocation(), Ctx.PlayerLocation) > EscapeCm ? AwayFor + StepSeconds : 0.f;
	return AwayFor >= EscapeSeconds ? EOCObjectiveResult::Succeed : EOCObjectiveResult::None;
}

// ---- Choice ----------------------------------------------------------------------------------

EOCObjectiveResult UOCObjectiveChoice::Evaluate(const FOCObjectiveContext& Ctx)
{
	if (!Ctx.bHasPlayer)
	{
		return EOCObjectiveResult::None;
	}
	const FOCChoiceOption* Picked = nullptr;
	if (FVector::DistSquared2D(Ctx.PlayerLocation, OptionA.Location) <= FMath::Square(RadiusCm))
	{
		Picked = &OptionA;
		Chosen = 0;
	}
	else if (FVector::DistSquared2D(Ctx.PlayerLocation, OptionB.Location) <= FMath::Square(RadiusCm))
	{
		Picked = &OptionB;
		Chosen = 1;
	}
	if (!Picked)
	{
		return EOCObjectiveResult::None;
	}
	if (Ctx.World && Picked->Milestone.IsValid())
	{
		if (UOCProgressionSubsystem* Prog = Ctx.World->GetGameInstance()->GetSubsystem<UOCProgressionSubsystem>())
		{
			Prog->CompleteMilestone(Picked->Milestone);
		}
	}
	UE_LOG(LogOpenCity, Log, TEXT("Mission: choice made: %s"), *Picked->Label.ToString());
	return EOCObjectiveResult::Succeed;
}
