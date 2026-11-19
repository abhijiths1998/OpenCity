#include "Misc/AutomationTest.h"
#include "Vehicles/OCRouteFollower.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOCRouteFollowerTest, "OpenCity.Core.Vehicles.RouteFollower",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FOCRouteFollowerTest::RunTest(const FString& Parameters)
{
	// A 200 m straight east, then a right-angle turn north (Unreal: -Y) for 100 m.
	TArray<FOCRoutePoint> R;
	for (const FVector& P : { FVector(0, 0, 0), FVector(10000, 0, 0), FVector(20000, 0, 0), FVector(20000, -10000, 0) })
	{
		FOCRoutePoint Pt;
		Pt.Pos = P;
		Pt.Limit = 20.0;
		R.Add(Pt);
	}
	FOCRouteFollower F;
	F.SetRoute(R, 30.0);
	TestEqual(TEXT("Length in metres"), F.GetLength(), 300.0, 0.01);

	FOCDriveCommand C = F.Step(FTransform(FRotator::ZeroRotator, FVector(0, 0, 0)), 0.0);
	TestTrue(TEXT("At rest on a straight: throttle"), C.Throttle > 0.5f && FMath::Abs(C.Steer) < 0.05f && C.Brake == 0.f);

	C = F.Step(FTransform(FRotator::ZeroRotator, FVector(1000, 300, 0)), 10.0);
	TestTrue(TEXT("Drifted right of the lane: steer left"), C.Steer < 0.f);
	C = F.Step(FTransform(FRotator::ZeroRotator, FVector(1000, -300, 0)), 10.0);
	TestTrue(TEXT("Drifted left: steer right"), C.Steer > 0.f);

	C = F.Step(FTransform(FRotator::ZeroRotator, FVector(17000, 0, 0)), 20.0);
	TestTrue(TEXT("Brakes for the corner ahead"), C.Brake > 0.f && C.Throttle == 0.f);
	TestTrue(TEXT("Corner speed below the limit"), F.TargetSpeed(200.0) < 10.0);

	C = F.Step(FTransform(FRotator(0, -90, 0), FVector(20000, -9500, 0)), 2.0);
	TestTrue(TEXT("Done at the end"), C.bDone && C.Brake == 1.f);
	TestTrue(TEXT("Direction at the end is north"), FVector::DotProduct(F.DirectionAt(F.GetLength() - 5.0), FVector(0, -1, 0)) > 0.99);
	return true;
}

#endif
