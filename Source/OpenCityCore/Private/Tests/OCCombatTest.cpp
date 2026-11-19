#include "Misc/AutomationTest.h"
#include "Combat/OCAmmo.h"
#include "Combat/OCCombatBrain.h"
#include "Combat/OCHealth.h"
#include "Population/OCCrowdSim.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace OCCombatTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOCOCAmmoRulesTest, "OpenCity.Core.Combat.Weapon.AmmoRules", OCCombatTest::Flags)

bool FOCOCAmmoRulesTest::RunTest(const FString& Parameters)
{
	FOCAmmo Ammo;
	Ammo.Equip(12, 1, 24);
	TestEqual(TEXT("Equip fills the magazine"), Ammo.InMagazine, 12);
	TestEqual(TEXT("Equip sets the reserve"), Ammo.Reserve, 24);
	TestFalse(TEXT("Full magazine cannot reload"), Ammo.CanReload());

	for (int32 s = 0; s < 5; ++s)
	{
		TestTrue(TEXT("Shot consumed"), Ammo.Consume());
	}
	TestEqual(TEXT("Magazine after 5 shots"), Ammo.InMagazine, 7);
	TestEqual(TEXT("Reserve untouched by firing"), Ammo.Reserve, 24);

	while (Ammo.Consume()) {}
	TestEqual(TEXT("Magazine empty"), Ammo.InMagazine, 0);
	TestFalse(TEXT("Empty magazine cannot fire"), Ammo.CanFire());
	TestFalse(TEXT("Consume on empty spends nothing"), Ammo.Consume());

	TestEqual(TEXT("Reload moves a full magazine"), Ammo.Reload(), 12);
	TestEqual(TEXT("Reserve reduced by reload"), Ammo.Reserve, 12);
	TestEqual(TEXT("Reload when full moves nothing"), Ammo.Reload(), 0);

	// Partial reserve: the last reload only tops up what is left.
	Ammo.Equip(12, 1, 5);
	for (int32 s = 0; s < 8; ++s) { Ammo.Consume(); }
	TestEqual(TEXT("Partial reload moves the whole reserve"), Ammo.Reload(), 5);
	TestEqual(TEXT("Magazine after partial reload"), Ammo.InMagazine, 9);
	TestFalse(TEXT("No reserve, no reload"), Ammo.CanReload());

	// Multi-round shots (e.g. a shotgun) need the full cost in the magazine.
	Ammo.Equip(3, 2, 0);
	TestTrue(TEXT("First 2-round shot"), Ammo.Consume());
	TestFalse(TEXT("1 round left cannot pay a 2-round shot"), Ammo.Consume());
	TestEqual(TEXT("Failed shot spends nothing"), Ammo.InMagazine, 1);

	Ammo.AddReserve(500, 120);
	TestEqual(TEXT("Reserve capped by MaxReserve"), Ammo.Reserve, 120);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOCOCDamageThroughCrowdSimTest, "OpenCity.Core.Combat.Weapon.DamageThroughCrowdSim", OCCombatTest::Flags)

bool FOCOCDamageThroughCrowdSimTest::RunTest(const FString& Parameters)
{
	// Applying damage through the crowd sim (what AOCPedestrian::ApplyDamage forwards to)
	// reduces health, kills at zero, and stops taking damage when dead.
	FOCCrowdSim Sim;
	FRandomStream Rng(11);
	const int32 Id = Sim.Spawn(FVector2D(0.0, 0.0), Rng);
	TestTrue(TEXT("Ped starts alive"), Sim.FindPed(Id)->Health > 0.f);

	const float Damage = 0.4f;
	TestTrue(TEXT("Takes damage"), Sim.Damage(Id, Damage));
	TestTrue(TEXT("Health fraction drops"), Sim.FindPed(Id)->Health == FMath::Max(0.f, 1.f - Damage));
	TestTrue(TEXT("Not dead after partial damage"), Sim.FindPed(Id)->Health > 0.f);

	TestTrue(TEXT("Dies at zero health"), Sim.Damage(Id, 1.f));
	TestTrue(TEXT("Dead ped health is zero"), Sim.FindPed(Id)->Health <= 0.f);
	TestTrue(TEXT("Dead ped state"), Sim.FindPed(Id)->State == EOCPedState::Dead);
	TestTrue(TEXT("No more damage after dead"), !Sim.Damage(Id, 0.5f));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOCOCHealthTest, "OpenCity.Core.Combat.Health", OCCombatTest::Flags)

bool FOCOCHealthTest::RunTest(const FString& Parameters)
{
	FOCHealth H;
	H.Reset(100.f);
	TestEqual(TEXT("Full"), H.Fraction(), 1.f);
	TestEqual(TEXT("Damage taken"), H.Apply(30.f, 10.0), 30.f);
	H.Regen(1.f, 12.0, 5.f, 10.f, 0.6f);
	TestEqual(TEXT("No regen right after a hit"), H.Current, 70.f);
	H.Regen(1.f, 16.0, 5.f, 10.f, 0.6f);
	TestEqual(TEXT("No regen above the cap"), H.Current, 70.f);
	H.Apply(30.f, 20.0);
	H.Regen(2.f, 26.0, 5.f, 10.f, 0.6f);
	TestEqual(TEXT("Regen after the delay"), H.Current, 60.f);
	H.Regen(10.f, 40.0, 5.f, 10.f, 0.6f);
	TestEqual(TEXT("Regen stops at the cap"), H.Current, 60.f);
	TestEqual(TEXT("Overkill only loses what is left"), H.Apply(500.f, 50.0), 60.f);
	TestTrue(TEXT("Dead"), H.IsDead());
	TestEqual(TEXT("Dead takes nothing"), H.Apply(5.f, 51.0), 0.f);
	H.Heal(50.f);
	TestTrue(TEXT("Dead does not heal"), H.IsDead());
	H.Reset(150.f);
	TestEqual(TEXT("Reset to the new max"), H.Current, 150.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOCOCCombatBrainTest, "OpenCity.Core.Combat.Brain", OCCombatTest::Flags)

bool FOCOCCombatBrainTest::RunTest(const FString& Parameters)
{
	FOCCombatBrainParams Params;
	FOCCombatBrain B;
	bool bFire = false;
	FOCCombatPerception P;
	P.DistanceCm = 1500.0;
	P.bLineOfSight = true;
	P.Now = 0.0;
	TestTrue(TEXT("Not hostile: idle"), B.Decide(P, Params, bFire) == EOCCombatAction::Idle && !bFire);

	P.bHostile = true;
	TestTrue(TEXT("Hostile at mid range: hold"), B.Decide(P, Params, bFire) == EOCCombatAction::Hold);
	TestFalse(TEXT("No shot before the reaction time"), bFire);
	P.Now = 1.0;
	B.Decide(P, Params, bFire);
	TestTrue(TEXT("Fires after reacting"), bFire);
	P.Now = 1.5;
	B.Decide(P, Params, bFire);
	TestFalse(TEXT("Paced by the fire interval"), bFire);
	P.Now = 2.2;
	B.Decide(P, Params, bFire);
	TestTrue(TEXT("Fires again after the interval"), bFire);

	P.bLineOfSight = false;
	TestTrue(TEXT("Lost sight: go looking"), B.Decide(P, Params, bFire) == EOCCombatAction::Approach && !bFire);
	P.bLineOfSight = true;
	P.Now = 2.3;
	B.Decide(P, Params, bFire);
	TestFalse(TEXT("Seeing again needs a fresh reaction"), bFire);

	P.DistanceCm = 300.0;
	TestTrue(TEXT("Too close: back off"), B.Decide(P, Params, bFire) == EOCCombatAction::Retreat);
	P.DistanceCm = 6000.0;
	P.Now = 10.0;
	TestTrue(TEXT("Far: close in"), B.Decide(P, Params, bFire) == EOCCombatAction::Approach);
	TestFalse(TEXT("No shots beyond engage range"), bFire);

	FOCCombatBrain Cop;
	FOCCombatPerception C;
	C.bArrestOnly = true;
	C.bLineOfSight = true;
	C.DistanceCm = 1000.0;
	TestTrue(TEXT("Heat 1 police walk up"), Cop.Decide(C, Params, bFire) == EOCCombatAction::Approach && !bFire);
	C.DistanceCm = 200.0;
	TestTrue(TEXT("Close enough: arrest"), Cop.Decide(C, Params, bFire) == EOCCombatAction::Arrest);

	TestTrue(TEXT("Close and still hits more than far and moving"),
		FOCCombatBrain::HitChance(500.0, 0.0, 1.0) > FOCCombatBrain::HitChance(4000.0, 1500.0, 1.0));
	TestTrue(TEXT("Hit chance stays in range"), FOCCombatBrain::HitChance(100000.0, 99999.0, 0.0) >= 0.05f && FOCCombatBrain::HitChance(0.0, 0.0, 10.0) <= 0.9f);
	return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS
#include "Economy/OCWallet.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOCOCWalletTest, "OpenCity.Core.Economy.Wallet", OCCombatTest::Flags)

bool FOCOCWalletTest::RunTest(const FString& Parameters)
{
	FOCWallet W;
	W.Earn(500);
	W.Earn(-50);
	TestEqual(TEXT("Earned"), W.Money, (int64)500);
	TestFalse(TEXT("Can't pay more than you have"), W.Pay(800));
	TestEqual(TEXT("Failed payment takes nothing"), W.Money, (int64)500);
	TestTrue(TEXT("Pays"), W.Pay(200));
	TestEqual(TEXT("Paid"), W.Money, (int64)300);
	TestEqual(TEXT("Fines take only what is there"), W.Take(1000), (int64)300);
	TestEqual(TEXT("Never negative"), W.Money, (int64)0);
	TestEqual(TEXT("Lifetime earnings kept"), W.TotalEarned, (int64)500);
	return true;
}
#endif
