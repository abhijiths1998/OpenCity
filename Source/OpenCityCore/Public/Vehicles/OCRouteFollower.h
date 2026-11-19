#pragma once

#include "CoreMinimal.h"

/** One point of a route a car drives (world cm), with the speeds allowed there. */
struct FOCRoutePoint
{
	FVector Pos = FVector::ZeroVector;
	double Along = 0.0;      // m from the route start (filled by Prepare)
	double MaxSpeed = 1e9;   // m/s allowed through this point (corners; filled by Prepare)
	double Limit = 1e9;      // m/s speed limit of the road from this point on
};

/** What to press this frame. */
struct FOCDriveCommand
{
	float Steer = 0.f;
	float Throttle = 0.f;
	float Brake = 0.f;
	bool bDone = false;
};

/**
 * Pure pursuit along a lane route with planned braking for corners and limits: the runtime
 * version of the dev tour autopilot (OCDevAutoDrive), used by mission cars (chase targets, tails,
 * pursuers). Pure and unit-tested (OpenCity.Core.Vehicles.RouteFollower); UOCAutopilotComponent
 * feeds it the car's pose every frame and applies the command.
 */
class OPENCITYCORE_API FOCRouteFollower
{
public:
	static constexpr double LateralAccel = 4.0;  // m/s^2 in corners
	static constexpr double BrakeDecel = 4.0;    // m/s^2 planned braking

	/** Distances and corner speeds; drops points closer than 0.5 m to the previous one. */
	static void Prepare(TArray<FOCRoutePoint>& Route);

	void SetRoute(TArray<FOCRoutePoint> InRoute, double InCapMps);
	bool HasRoute() const { return Route.Num() >= 2; }

	/** Steering/throttle/brake for a car at Pose going SpeedMps; bDone at the end of the route. */
	FOCDriveCommand Step(const FTransform& Pose, double SpeedMps);

	double GetAlong() const { return Along; }
	double GetLength() const { return Route.Num() ? Route.Last().Along : 0.0; }
	FVector PointAt(double AlongM) const;
	/** Direction of travel at AlongM (unit, plan view). */
	FVector DirectionAt(double AlongM) const;
	double TargetSpeed(double AlongM) const;

private:
	double SegAlong(int32 i, const FVector& P, double& OutT) const;

	TArray<FOCRoutePoint> Route;
	double CapMps = 30.0;
	int32 Seg = 0;
	double Along = 0.0;
};
