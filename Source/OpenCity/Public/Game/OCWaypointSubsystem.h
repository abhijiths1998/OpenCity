#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "OCWaypointSubsystem.generated.h"

/**
 * Where the player is headed (M9): a waypoint set on the map, or else the current mission
 * objective's place, or else the nearest offered mission. The route follows the road graph over
 * open roads (UOCAutopilotComponent::BuildRoute) and is re-planned every few seconds as the player
 * moves. A map waypoint clears itself on arrival. Read by the minimap, the map and the HUD.
 */
UCLASS()
class OPENCITY_API UOCWaypointSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	void SetWaypoint(const FVector& WorldLocation);
	void ClearWaypoint();
	bool HasManualWaypoint() const { return bManual; }

	/** The current target (false if none). */
	bool GetTarget(FVector& Out) const;
	const TArray<FVector>& GetRoute() const { return Route; }
	/** Metres along the route still to go (0 without one). */
	float GetRouteMetres() const { return RouteMetres; }

	/** Re-plan now (after a change). */
	void Refresh();

private:
	FVector ManualTarget = FVector::ZeroVector;
	bool bManual = false;
	FVector CurrentTarget = FVector::ZeroVector;
	bool bHasTarget = false;
	TArray<FVector> Route;
	float RouteMetres = 0.f;
	FVector RoutedFrom = FVector::ZeroVector;
	FVector RoutedTo = FVector::ZeroVector;
	FTimerHandle Timer;
};
