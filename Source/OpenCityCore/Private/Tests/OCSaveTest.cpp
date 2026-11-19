#include "Misc/AutomationTest.h"
#include "Save/OCSaveData.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOCSaveVersionTest, "OpenCity.Core.Save.Versions",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FOCSaveVersionTest::RunTest(const FString& Parameters)
{
	FOCSaveData Current;
	Current.Version = OCSave::CurrentVersion;
	Current.Money = 1234;
	TestTrue(TEXT("Current version loads"), OCSave::Upgrade(Current) == OCSave::EUpgrade::Ok);
	TestEqual(TEXT("Loading leaves the data alone"), Current.Money, (int64)1234);

	FOCSaveData Blank; // version 0: not a save at all (or corrupt)
	TestTrue(TEXT("Version 0 is refused, not guessed at"), OCSave::Upgrade(Blank) == OCSave::EUpgrade::TooOld);

	FOCSaveData Future;
	Future.Version = OCSave::CurrentVersion + 1;
	TestTrue(TEXT("A newer build's save is refused cleanly"), OCSave::Upgrade(Future) == OCSave::EUpgrade::TooNew);

	FOCSaveData D;
	D.Version = OCSave::CurrentVersion;
	D.LastMission = TEXT("La Fornace");
	D.MissionsCompleted = 7;
	D.Money = 12500;
	D.PlaySeconds = 2.0f * 3600.f + 14.f * 60.f;
	TestEqual(TEXT("Slot description"), OCSave::Describe(D), FString(TEXT("La Fornace - 7 missions - 12500 EUR - 2h 14m")));
	return true;
}

#endif
