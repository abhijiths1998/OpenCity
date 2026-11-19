#include "Vehicles/OCRouteFollower.h"

void FOCRouteFollower::Prepare(TArray<FOCRoutePoint>& R)
{
	TArray<FOCRoutePoint> Clean;
	for (const FOCRoutePoint& P : R)
	{
		if (Clean.IsEmpty() || FVector::Dist(Clean.Last().Pos, P.Pos) >= 50.0)
		{
			Clean.Add(P);
		}
	}
	for (int32 i = 0; i < Clean.Num(); ++i)
	{
		Clean[i].Along = i == 0 ? 0.0 : Clean[i - 1].Along + FVector::Dist(Clean[i - 1].Pos, Clean[i].Pos) / 100.0;
		Clean[i].MaxSpeed = 1e9;
	}
	for (int32 i = 1; i + 1 < Clean.Num(); ++i)
	{
		const FVector In = (Clean[i].Pos - Clean[i - 1].Pos).GetSafeNormal2D();
		const FVector Out = (Clean[i + 1].Pos - Clean[i].Pos).GetSafeNormal2D();
		const double Turn = FMath::Acos(FMath::Clamp(FVector::DotProduct(In, Out), -1.0, 1.0));
		if (Turn < FMath::DegreesToRadians(6.0))
		{
			continue;
		}
		const double Span = FMath::Clamp(FMath::Min(Clean[i].Along - Clean[i - 1].Along, Clean[i + 1].Along - Clean[i].Along), 4.0, 25.0);
		Clean[i].MaxSpeed = FMath::Max(3.0, FMath::Sqrt(LateralAccel * Span / Turn));
	}
	R = MoveTemp(Clean);
}

void FOCRouteFollower::SetRoute(TArray<FOCRoutePoint> InRoute, double InCapMps)
{
	Prepare(InRoute);
	Route = MoveTemp(InRoute);
	CapMps = FMath::Max(1.0, InCapMps);
	Seg = 0;
	Along = 0.0;
}

double FOCRouteFollower::SegAlong(int32 i, const FVector& P, double& OutT) const
{
	const FVector A = Route[i].Pos, B = Route[i + 1].Pos;
	const FVector AB = B - A;
	const double L2 = FMath::Max(1.0, AB.SizeSquared2D());
	OutT = FVector::DotProduct(FVector(P.X - A.X, P.Y - A.Y, 0.0), FVector(AB.X, AB.Y, 0.0)) / L2;
	return Route[i].Along + FMath::Clamp(OutT, 0.0, 1.0) * (Route[i + 1].Along - Route[i].Along);
}

FVector FOCRouteFollower::PointAt(double AlongM) const
{
	for (int32 i = 0; i + 1 < Route.Num(); ++i)
	{
		if (AlongM <= Route[i + 1].Along)
		{
			const double Span = FMath::Max(0.01, Route[i + 1].Along - Route[i].Along);
			return FMath::Lerp(Route[i].Pos, Route[i + 1].Pos, FMath::Clamp((AlongM - Route[i].Along) / Span, 0.0, 1.0));
		}
	}
	return Route.Num() ? Route.Last().Pos : FVector::ZeroVector;
}

FVector FOCRouteFollower::DirectionAt(double AlongM) const
{
	return (PointAt(AlongM + 2.0) - PointAt(AlongM - 2.0)).GetSafeNormal2D();
}

double FOCRouteFollower::TargetSpeed(double AlongM) const
{
	double V = FMath::Min(CapMps, Route.IsValidIndex(Seg) ? Route[Seg].Limit : CapMps);
	for (int32 i = Seg; i < Route.Num(); ++i)
	{
		const double D = Route[i].Along - AlongM;
		if (D < -1.0) continue;
		const double Allowed = FMath::Min(Route[i].MaxSpeed, Route[i].Limit);
		V = FMath::Min(V, FMath::Sqrt(FMath::Square(Allowed) + 2.0 * BrakeDecel * FMath::Max(0.0, D)));
		if (D > 400.0) break;
	}
	const double ToEnd = GetLength() - AlongM;
	return FMath::Min(V, FMath::Sqrt(2.0 * BrakeDecel * FMath::Max(0.0, ToEnd)) + 1.0);
}

FOCDriveCommand FOCRouteFollower::Step(const FTransform& Pose, double SpeedMps)
{
	FOCDriveCommand Cmd;
	if (!HasRoute())
	{
		Cmd.bDone = true;
		Cmd.Brake = 1.f;
		return Cmd;
	}
	const FVector Pos = Pose.GetLocation();
	double T = 0.0;
	Along = SegAlong(Seg, Pos, T);
	while (T >= 1.0 && Seg + 2 < Route.Num())
	{
		++Seg;
		Along = SegAlong(Seg, Pos, T);
	}
	if (GetLength() - Along < 8.0 && Seg + 2 >= Route.Num())
	{
		Cmd.bDone = true;
		Cmd.Brake = 1.f;
		return Cmd;
	}
	// Pure pursuit on a point ahead (at least 3.5 m, so tight alley turns aren't cut).
	const double Lookahead = FMath::Clamp(SpeedMps * 0.9, 3.5, 35.0);
	const FVector Local = Pose.InverseTransformPosition(PointAt(Along + Lookahead));
	const double SteerDeg = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
	const double Err = TargetSpeed(Along) - SpeedMps;
	Cmd.Steer = (float)FMath::Clamp(SteerDeg / 25.0, -1.0, 1.0);
	Cmd.Throttle = (float)FMath::Clamp(Err / 4.0, 0.0, 1.0);
	Cmd.Brake = (float)(Err < -1.5 ? FMath::Clamp(-Err / 4.0, 0.0, 1.0) : 0.0);
	return Cmd;
}
