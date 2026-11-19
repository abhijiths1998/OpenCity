#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Vehicles/OCRouteFollower.h"
#include "OCAutopilotComponent.generated.h"

class AOCVehicle;

/**
 * Drives an AOCVehicle with nobody at the wheel along the roads (M8 mission cars: chase targets,
 * tails, pursuers). FOCRouteFollower decides; this applies the inputs. Ticks only while driving
 * (steering needs input every frame). A car that sits stuck for StuckSeconds is put back on its
 * route a little further on, out of trouble.
 */
UCLASS(ClassGroup = (OpenCity))
class OPENCITY_API UOCAutopilotComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOCAutopilotComponent();

	/** Fastest open road path from the car to To (world cm), driven at up to CapKmh. */
	bool DriveTo(const FVector& To, float CapKmh);
	void Stop();

	bool IsDriving() const { return bDriving; }
	bool HasArrived() const { return bArrived; }
	double GetRemainingM() const { return Follower.GetLength() - Follower.GetAlong(); }

	/** Lane route between two world points over open roads (right-hand lanes); false if none. */
	static bool BuildRoute(const UWorld* World, const FVector& From, const FVector& To, TArray<FOCRoutePoint>& Out);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	AOCVehicle* Car() const;

	FOCRouteFollower Follower;
	bool bDriving = false;
	bool bArrived = false;
	float StuckFor = 0.f;
};
