#include "Game/OCWaypointSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Missions/OCMissionSubsystem.h"
#include "OCLog.h"
#include "TimerManager.h"
#include "Vehicles/OCAutopilotComponent.h"

namespace OCWaypoint
{
	constexpr float Interval = 0.5f;
	constexpr double ArriveCm = 3000.0;
	constexpr double ReplanMovedCm = 4000.0;   // re-plan once the player has moved this far
}

bool UOCWaypointSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UOCWaypointSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	InWorld.GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateUObject(this, &UOCWaypointSubsystem::Refresh), OCWaypoint::Interval, true);
}

void UOCWaypointSubsystem::SetWaypoint(const FVector& WorldLocation)
{
	ManualTarget = WorldLocation;
	bManual = true;
	RoutedTo = FVector(1e9);
	Refresh();
}

void UOCWaypointSubsystem::ClearWaypoint()
{
	bManual = false;
	RoutedTo = FVector(1e9);
	Refresh();
}

bool UOCWaypointSubsystem::GetTarget(FVector& Out) const
{
	Out = CurrentTarget;
	return bHasTarget;
}

void UOCWaypointSubsystem::Refresh()
{
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}
	const FVector At = Pawn->GetActorLocation();

	// What to aim for: the map waypoint, the objective, or the nearest offered mission.
	bHasTarget = false;
	if (bManual)
	{
		if (FVector::Dist2D(At, ManualTarget) < OCWaypoint::ArriveCm)
		{
			bManual = false;
		}
		else
		{
			CurrentTarget = ManualTarget;
			bHasTarget = true;
		}
	}
	if (!bHasTarget)
	{
		if (const UOCMissionSubsystem* Missions = World->GetSubsystem<UOCMissionSubsystem>())
		{
			if (const UOCObjective* Obj = Missions->IsMissionActive() ? Missions->GetCurrentObjective() : nullptr)
			{
				const FVector W = Obj->GetWaypoint();
				if (!W.IsNearlyZero())
				{
					CurrentTarget = W;
					bHasTarget = true;
				}
			}
			else if (!Missions->IsMissionActive())
			{
				double Best = 1e18;
				for (const UOCMissionData* M : Missions->GetAvailableMissions())
				{
					const double D = FVector::DistSquared2D(At, M->StartLocation);
					if (!M->StartLocation.IsNearlyZero() && D < Best)
					{
						Best = D;
						CurrentTarget = M->StartLocation;
						bHasTarget = true;
					}
				}
			}
		}
	}
	if (!bHasTarget)
	{
		Route.Reset();
		RouteMetres = 0.f;
		return;
	}
	if (FVector::Dist2D(RoutedTo, CurrentTarget) < 500.0 && FVector::Dist2D(RoutedFrom, At) < OCWaypoint::ReplanMovedCm && !Route.IsEmpty())
	{
		return; // still good
	}
	TArray<FOCRoutePoint> Points;
	Route.Reset();
	RouteMetres = 0.f;
	if (UOCAutopilotComponent::BuildRoute(World, At, CurrentTarget, Points))
	{
		Route.Add(At);
		for (const FOCRoutePoint& P : Points)
		{
			RouteMetres += FVector::Dist(Route.Last(), P.Pos) / 100.f;
			Route.Add(P.Pos);
		}
		RouteMetres += FVector::Dist(Route.Last(), CurrentTarget) / 100.f;
		Route.Add(CurrentTarget);
	}
	RoutedFrom = At;
	RoutedTo = CurrentTarget;
}
