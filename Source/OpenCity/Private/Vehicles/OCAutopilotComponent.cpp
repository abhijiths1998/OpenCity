#include "Vehicles/OCAutopilotComponent.h"

#include "ChaosVehicleMovementComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "OCLog.h"
#include "Progression/OCProgressionSubsystem.h"
#include "Vehicles/OCVehicle.h"
#include "World/OCLaneGraph.h"
#include "World/OCRoadGraph.h"

namespace OCAutopilot
{
	constexpr float StuckSeconds = 4.f;
	constexpr double StuckSpeedMps = 1.0;
	constexpr double SkipAheadM = 20.0;

	/** Every drivable segment's lanes (the road asset's lane graph is the traffic subset). Built once per road graph. */
	const FOCLaneGraph& AllLanes(const FOCRoadGraph& Roads)
	{
		static const FOCRoadGraph* CachedFor = nullptr;
		static FOCLaneGraph Lanes;
		if (CachedFor != &Roads)
		{
			Lanes = FOCLaneGraph();
			Lanes.Build(Roads);
			CachedFor = &Roads;
		}
		return Lanes;
	}
}

UOCAutopilotComponent::UOCAutopilotComponent()
{
	PrimaryComponentTick.bCanEverTick = true; // per-frame steering while driving
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

AOCVehicle* UOCAutopilotComponent::Car() const
{
	return Cast<AOCVehicle>(GetOwner());
}

bool UOCAutopilotComponent::BuildRoute(const UWorld* World, const FVector& From, const FVector& To, TArray<FOCRoutePoint>& Out)
{
	Out.Reset();
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	const UOCProgressionSubsystem* Prog = GI ? GI->GetSubsystem<UOCProgressionSubsystem>() : nullptr;
	const FOCRoadGraph* Roads = Prog ? Prog->GetRoadGraph() : nullptr;
	if (!Roads)
	{
		return false;
	}
	const FOCLaneGraph& Lanes = OCAutopilot::AllLanes(*Roads);
	const int32 A = Roads->FindNearestNode(From);
	const int32 B = Roads->FindNearestNode(To);
	TArray<int32> Nodes = Roads->FindPath(A, B, Prog->GetClosedGates());
	if (Nodes.Num() < 2 && A != INDEX_NONE && A == B)
	{
		// Start and end on the same junction: just the first road out of it.
		for (const int32 s : Roads->SegmentsAt(A))
		{
			const FOCRoadSegment& S = Roads->GetSegments()[s];
			if (S.AllowsFrom(A))
			{
				Nodes = { A, S.A == A ? S.B : S.A };
				break;
			}
		}
	}
	for (int32 i = 0; i + 1 < Nodes.Num(); ++i)
	{
		int32 Seg = INDEX_NONE;
		for (const int32 s : Roads->SegmentsAt(Nodes[i]))
		{
			const FOCRoadSegment& S = Roads->GetSegments()[s];
			if ((S.A == Nodes[i] && S.B == Nodes[i + 1]) || (S.B == Nodes[i] && S.A == Nodes[i + 1]))
			{
				Seg = s;
				break;
			}
		}
		const TArray<int32> SegLanes = Seg != INDEX_NONE ? Lanes.GetSegmentLanes(Seg, Nodes[i]) : TArray<int32>();
		if (SegLanes.IsEmpty())
		{
			continue;
		}
		const FOCLane& L = Lanes.GetLanes()[SegLanes[0]];
		const double Limit = FMath::Max(10.0, (double)Roads->GetSegments()[Seg].SpeedKmh) / 3.6;
		FOCRoutePoint P0; P0.Pos = L.Start; P0.Limit = Limit;
		FOCRoutePoint P1; P1.Pos = L.End; P1.Limit = Limit;
		Out.Add(P0);
		Out.Add(P1);
	}
	return Out.Num() >= 2;
}

bool UOCAutopilotComponent::DriveTo(const FVector& To, float CapKmh)
{
	AOCVehicle* V = Car();
	TArray<FOCRoutePoint> Route;
	if (!V || !BuildRoute(GetWorld(), V->GetActorLocation(), To, Route))
	{
		UE_LOG(LogOpenCity, Warning, TEXT("Autopilot: %s has no road to %s"), *GetNameSafe(GetOwner()), *To.ToCompactString());
		return false;
	}
	Follower.SetRoute(MoveTemp(Route), CapKmh / 3.6);
	if (UChaosVehicleMovementComponent* M = V->GetVehicleMovementComponent())
	{
		M->SetRequiresControllerForInputs(false); // nobody possesses a mission car
	}
	bDriving = true;
	bArrived = false;
	StuckFor = 0.f;
	SetComponentTickEnabled(true);
	return true;
}

void UOCAutopilotComponent::Stop()
{
	bDriving = false;
	SetComponentTickEnabled(false);
	if (AOCVehicle* V = Car())
	{
		if (UChaosVehicleMovementComponent* M = V->GetVehicleMovementComponent())
		{
			M->SetThrottleInput(0.f);
			M->SetSteeringInput(0.f);
			M->SetBrakeInput(1.f);
		}
	}
}

void UOCAutopilotComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AOCVehicle* V = Car();
	UChaosVehicleMovementComponent* M = V ? V->GetVehicleMovementComponent() : nullptr;
	if (!bDriving || !M || V->IsWrecked() || V->HasDriver())
	{
		Stop(); // wrecked, or someone (the player) took the wheel
		return;
	}
	const double SpeedMps = V->GetSpeedKmh() / 3.6;
	const FOCDriveCommand Cmd = Follower.Step(V->GetActorTransform(), SpeedMps);
	if (Cmd.bDone)
	{
		bArrived = true;
		Stop();
		return;
	}
	M->SetHandbrakeInput(false);
	M->SetSteeringInput(Cmd.Steer);
	M->SetThrottleInput(Cmd.Throttle);
	M->SetBrakeInput(Cmd.Brake);

	// Stuck against something: put it back on its route a little further on.
	StuckFor = (SpeedMps < OCAutopilot::StuckSpeedMps && Cmd.Throttle > 0.3f) ? StuckFor + DeltaTime : 0.f;
	if (StuckFor > OCAutopilot::StuckSeconds)
	{
		StuckFor = 0.f;
		const double At = Follower.GetAlong() + OCAutopilot::SkipAheadM;
		const FVector P = Follower.PointAt(At) + FVector(0.0, 0.0, 80.0);
		V->SetActorLocationAndRotation(P, Follower.DirectionAt(At).Rotation(), false, nullptr, ETeleportType::ResetPhysics);
		UE_LOG(LogOpenCity, Log, TEXT("Autopilot: %s was stuck, moved on %.0f m"), *V->GetName(), OCAutopilot::SkipAheadM);
	}
}
