#include "Game/OCShopSubsystem.h"

#include "Combat/OCWeaponComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Game/OCEconomySubsystem.h"
#include "Game/OCGameFlowSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Missions/OCMissionMarker.h"
#include "OCLog.h"
#include "Player/OCCharacter.h"
#include "TimerManager.h"
#include "Vehicles/OCVehicle.h"
#include "Vehicles/OCVehicleComponents.h"
#include "Wanted/OCWantedSubsystem.h"
#include "World/OCRoadGraph.h"

#define LOCTEXT_NAMESPACE "OCShop"

namespace OCShop
{
	constexpr float RingCm = 450.f;
}

bool UOCShopSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UOCShopSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	GarageRing = InWorld.SpawnActor<AOCMissionMarker>(FVector(0.0, 0.0, -30000.0), FRotator::ZeroRotator, Params);
	AmmoRing = InWorld.SpawnActor<AOCMissionMarker>(FVector(0.0, 0.0, -30000.0), FRotator::ZeroRotator, Params);
	InWorld.GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateUObject(this, &UOCShopSubsystem::Update), 0.5f, true);
}

TArray<FVector> UOCShopSubsystem::GetShopLocations() const
{
	const UOCShopSettings* S = GetDefault<UOCShopSettings>();
	return { FOCRoadGraph::LayoutToWorld(S->GarageLayoutM.X, S->GarageLayoutM.Y, S->GarageLayoutM.Z), FOCRoadGraph::LayoutToWorld(S->AmmoLayoutM.X, S->AmmoLayoutM.Y, S->AmmoLayoutM.Z) };
}

void UOCShopSubsystem::Update()
{
	UWorld* World = GetWorld();
	const APlayerController* PC = World->GetFirstPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const TArray<FVector> Places = GetShopLocations();
	AOCMissionMarker* Rings[] = { GarageRing.Get(), AmmoRing.Get() };
	for (int32 i = 0; i < 2; ++i)
	{
		AOCMissionMarker* Ring = Rings[i];
		if (Ring && !Ring->IsShown())
		{
			FHitResult Hit;
			if (World->LineTraceSingleByObjectType(Hit, Places[i] + FVector(0.0, 0.0, 800.0), Places[i] - FVector(0.0, 0.0, 2000.0), FCollisionObjectQueryParams(ECC_WorldStatic)))
			{
				Ring->Show(nullptr, Hit.ImpactPoint, OCShop::RingCm, FLinearColor(0.1f, 0.75f, 0.7f));
			}
		}
	}
	if (!Pawn)
	{
		return;
	}
	const bool bGarageNow = GarageRing && GarageRing->IsShown() && FVector::Dist2D(Pawn->GetActorLocation(), GarageRing->GetActorLocation()) < OCShop::RingCm;
	const bool bAmmoNow = AmmoRing && AmmoRing->IsShown() && FVector::Dist2D(Pawn->GetActorLocation(), AmmoRing->GetActorLocation()) < OCShop::RingCm;
	if (bGarageNow && !bInGarage)
	{
		Respray();
	}
	if (bAmmoNow && !bInAmmo)
	{
		SellAmmo();
	}
	bInGarage = bGarageNow;
	bInAmmo = bAmmoNow;
}

void UOCShopSubsystem::Respray()
{
	UWorld* World = GetWorld();
	UOCGameFlowSubsystem* Flow = World->GetSubsystem<UOCGameFlowSubsystem>();
	AOCVehicle* Car = Cast<AOCVehicle>(World->GetFirstPlayerController()->GetPawn());
	UOCEconomySubsystem* Economy = World->GetGameInstance()->GetSubsystem<UOCEconomySubsystem>();
	const int32 Price = GetDefault<UOCShopSettings>()->ResprayPrice;
	if (!Car)
	{
		if (Flow) Flow->ShowBigMessage(FText::GetEmpty(), LOCTEXT("BringCar", "Officina: bring a car in for a repair and a new colour."), 3.f);
		return;
	}
	if (Car->IsWrecked())
	{
		if (Flow) Flow->ShowBigMessage(FText::GetEmpty(), LOCTEXT("Wreck", "Beppe: that one's scrap. Find another."), 3.f);
		return;
	}
	if (!Economy || !Economy->Pay(Price, TEXT("respray")))
	{
		if (Flow) Flow->ShowBigMessage(FText::GetEmpty(), FText::Format(LOCTEXT("TooPoor", "Officina: a respray is EUR {0}."), Price), 3.f);
		return;
	}
	Car->GetDamage()->Repair();
	const FLinearColor Colour = FLinearColor::MakeFromHSV8((uint8)FMath::RandRange(0, 255), (uint8)FMath::RandRange(90, 220), (uint8)FMath::RandRange(60, 230));
	Car->SetPaint(Colour, 0.f);
	// A new colour and the plates swapped: the police lose the description.
	if (UOCWantedSubsystem* Wanted = World->GetSubsystem<UOCWantedSubsystem>(); Wanted && Wanted->IsWanted())
	{
		Wanted->ClearHeat();
	}
	if (Flow) Flow->ShowBigMessage(LOCTEXT("Officina", "OFFICINA"), FText::Format(LOCTEXT("Done", "Repaired and resprayed.  -EUR {0}"), Price), 3.f);
	UE_LOG(LogOpenCity, Log, TEXT("Shop: respray %s"), *Car->GetName());
}

void UOCShopSubsystem::SellAmmo()
{
	UWorld* World = GetWorld();
	UOCGameFlowSubsystem* Flow = World->GetSubsystem<UOCGameFlowSubsystem>();
	AOCCharacter* Char = Cast<AOCCharacter>(World->GetFirstPlayerController()->GetPawn());
	UOCEconomySubsystem* Economy = World->GetGameInstance()->GetSubsystem<UOCEconomySubsystem>();
	const UOCShopSettings* S = GetDefault<UOCShopSettings>();
	if (!Char || !Char->GetWeapon() || !Char->GetWeapon()->GetEquippedWeapon())
	{
		return;
	}
	if (!Economy || !Economy->Pay(S->AmmoPrice, TEXT("ammo")))
	{
		if (Flow) Flow->ShowBigMessage(FText::GetEmpty(), FText::Format(LOCTEXT("AmmoPoor", "Munizioni: {0} rounds for EUR {1}."), S->AmmoRounds, S->AmmoPrice), 3.f);
		return;
	}
	Char->GetWeapon()->AddAmmo(S->AmmoRounds);
	if (Flow) Flow->ShowBigMessage(LOCTEXT("Munizioni", "MUNIZIONI"), FText::Format(LOCTEXT("Bought", "+{0} rounds  -EUR {1}"), S->AmmoRounds, S->AmmoPrice), 3.f);
	UE_LOG(LogOpenCity, Log, TEXT("Shop: sold %d rounds"), S->AmmoRounds);
}

#undef LOCTEXT_NAMESPACE
