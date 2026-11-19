#include "Game/OCSaveSubsystem.h"

#include "Combat/OCWeaponComponent.h"
#include "Engine/World.h"
#include "Game/OCEconomySubsystem.h"
#include "Game/OCGameFlowSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Missions/OCMissionSubsystem.h"
#include "OCLog.h"
#include "Player/OCCharacter.h"
#include "Progression/OCProgressionSubsystem.h"
#include "Vehicles/OCDrivable.h"
#include "Vehicles/OCVehicle.h"
#include "Wanted/OCWantedSubsystem.h"
#include "World/OCRoadGraph.h"
#include "World/OCWorldStateSubsystem.h"

#define LOCTEXT_NAMESPACE "OCSave"

const TCHAR* UOCSaveSubsystem::AutosaveSlot = TEXT("Autosave");

TArray<FString> UOCSaveSubsystem::ManualSlots()
{
	return { TEXT("Slot1"), TEXT("Slot2"), TEXT("Slot3") };
}

void UOCSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Autosave after every mission passed (the mission subsystem lives in the world, so hook each world).
	FWorldDelegates::OnPostWorldInitialization.AddWeakLambda(this, [this](UWorld* World, const UWorld::InitializationValues)
	{
		if (!World || !World->IsGameWorld())
		{
			return;
		}
		World->OnWorldBeginPlay.AddWeakLambda(this, [this, World]()
		{
			WorldSecondsAtLoad = World->GetTimeSeconds();
			if (UOCMissionSubsystem* Missions = World->GetSubsystem<UOCMissionSubsystem>())
			{
				Missions->OnMissionEnded.AddWeakLambda(this, [this, World](const UOCMissionData* Mission, EOCMissionOutcome Outcome)
				{
					if (Outcome == EOCMissionOutcome::Succeeded && Mission)
					{
						LastMission = FString::Printf(TEXT("Mission %d %s"), Mission->StoryIndex, *Mission->DisplayName.ToString());
						HandleMissionEnded(World);
					}
				});
			}
		});
	});
}

void UOCSaveSubsystem::HandleMissionEnded(UWorld* World)
{
	// A moment after the mission ends, so its outcome (milestones, money) is in.
	FTimerHandle H;
	World->GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, World]()
	{
		if (IsValid(World) && Save(World, AutosaveSlot))
		{
			if (UOCGameFlowSubsystem* Flow = World->GetSubsystem<UOCGameFlowSubsystem>())
			{
				Flow->ShowBigMessage(FText::GetEmpty(), LOCTEXT("Autosaved", "Game saved"), 2.f);
			}
		}
	}), 1.f, false);
}

float UOCSaveSubsystem::GetPlaySeconds(const UWorld* World) const
{
	return PlaySecondsAtLoad + (World ? (float)(World->GetTimeSeconds() - WorldSecondsAtLoad) : 0.f);
}

FText UOCSaveSubsystem::CanSave(const UWorld* World) const
{
	if (!World)
	{
		return LOCTEXT("NoWorld", "Not in the game.");
	}
	if (const UOCMissionSubsystem* Missions = World->GetSubsystem<UOCMissionSubsystem>(); Missions && Missions->IsMissionActive())
	{
		return LOCTEXT("InMission", "You can't save during a mission.");
	}
	if (const UOCWantedSubsystem* Wanted = World->GetSubsystem<UOCWantedSubsystem>(); Wanted && Wanted->IsWanted())
	{
		return LOCTEXT("Wanted", "You can't save while the police are after you.");
	}
	if (const UOCGameFlowSubsystem* Flow = World->GetSubsystem<UOCGameFlowSubsystem>(); Flow && Flow->IsPlayerDown())
	{
		return LOCTEXT("Down", "Not now.");
	}
	return FText::GetEmpty();
}

bool UOCSaveSubsystem::Save(const UWorld* World, const FString& Slot)
{
	if (!CanSave(World).IsEmpty() && Slot != AutosaveSlot)
	{
		return false;
	}
	const APlayerController* PC = World->GetFirstPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return false;
	}
	UOCSaveGame* Game = Cast<UOCSaveGame>(UGameplayStatics::CreateSaveGameObject(UOCSaveGame::StaticClass()));
	FOCSaveData& D = Game->Data;
	D.Version = OCSave::CurrentVersion;
	D.SavedAt = FDateTime::Now();
	D.PlaySeconds = GetPlaySeconds(World);
	D.PlayerLocation = Pawn->GetActorLocation();
	D.PlayerRotation = Pawn->GetActorRotation();
	if (const UOCWorldStateSubsystem* WS = World->GetSubsystem<UOCWorldStateSubsystem>())
	{
		D.Hour = WS->GetTimeOfDay();
	}
	if (const UOCProgressionSubsystem* Prog = GetGameInstance()->GetSubsystem<UOCProgressionSubsystem>())
	{
		D.Milestones = Prog->GetCompletedMilestones();
	}
	if (const UOCMissionSubsystem* Missions = World->GetSubsystem<UOCMissionSubsystem>())
	{
		for (const UOCMissionData* M : Missions->GetCampaign())
		{
			D.MissionsCompleted += Missions->IsCompleted(M) ? 1 : 0;
		}
	}
	D.LastMission = LastMission;
	if (const UOCEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UOCEconomySubsystem>())
	{
		D.Money = Economy->GetMoney();
		D.TotalEarned = Economy->GetTotalEarned();
	}
	const AOCVehicle* Car = Cast<AOCVehicle>(Pawn);
	const APawn* Walker = Car ? Car->GetDriverPawn() : Pawn;
	if (const AOCCharacter* Char = Cast<AOCCharacter>(Walker))
	{
		D.AmmoReserve = Char->GetWeapon() ? Char->GetWeapon()->GetAmmoReserve() : -1;
	}
	if (Car)
	{
		D.bHasVehicle = true;
		D.VehicleClass = Car->GetClass()->GetPathName();
		D.VehiclePaint = Car->GetPaint();
	}
	const bool bOk = UGameplayStatics::SaveGameToSlot(Game, Slot, 0);
	UE_LOG(LogOpenCity, Log, TEXT("Save: %s %s (%s)"), *Slot, bOk ? TEXT("written") : TEXT("FAILED"), *OCSave::Describe(D));
	return bOk;
}

bool UOCSaveSubsystem::ReadSlot(const FString& Slot, FOCSaveData& Out) const
{
	if (!UGameplayStatics::DoesSaveGameExist(Slot, 0))
	{
		return false;
	}
	const UOCSaveGame* Game = Cast<UOCSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (!Game)
	{
		return false;
	}
	Out = Game->Data;
	return true;
}

bool UOCSaveSubsystem::HasSave(const FString& Slot) const
{
	return UGameplayStatics::DoesSaveGameExist(Slot, 0);
}

FString UOCSaveSubsystem::DescribeSlot(const FString& Slot) const
{
	FOCSaveData D;
	if (!ReadSlot(Slot, D))
	{
		return TEXT("Empty");
	}
	return OCSave::Upgrade(D) == OCSave::EUpgrade::Ok
		? FString::Printf(TEXT("%s   (%s)"), *OCSave::Describe(D), *D.SavedAt.ToString(TEXT("%d.%m %H:%M")))
		: TEXT("Unreadable save");
}

FString UOCSaveSubsystem::NewestSlot() const
{
	FString Best;
	FDateTime BestTime = FDateTime::MinValue();
	TArray<FString> Slots = ManualSlots();
	Slots.Add(AutosaveSlot);
	for (const FString& S : Slots)
	{
		FOCSaveData D;
		if (ReadSlot(S, D) && OCSave::Upgrade(D) == OCSave::EUpgrade::Ok && D.SavedAt > BestTime)
		{
			BestTime = D.SavedAt;
			Best = S;
		}
	}
	return Best;
}

bool UOCSaveSubsystem::Load(UWorld* World, const FString& Slot, FText& OutError)
{
	FOCSaveData D;
	if (!ReadSlot(Slot, D))
	{
		OutError = LOCTEXT("NoSave", "There is no save in that slot.");
		return false;
	}
	switch (OCSave::Upgrade(D))
	{
	case OCSave::EUpgrade::TooOld: OutError = LOCTEXT("TooOld", "That save is too old for this version of the game."); return false;
	case OCSave::EUpgrade::TooNew: OutError = LOCTEXT("TooNew", "That save was made by a newer version of the game."); return false;
	default: break;
	}
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->GetPawn())
	{
		OutError = LOCTEXT("NoPlayer", "Not in the game.");
		return false;
	}
	if (UOCMissionSubsystem* Missions = World->GetSubsystem<UOCMissionSubsystem>())
	{
		Missions->AbortMission(TEXT("loading a save"));
	}
	if (UOCWantedSubsystem* Wanted = World->GetSubsystem<UOCWantedSubsystem>())
	{
		Wanted->ClearHeat();
	}
	if (UOCProgressionSubsystem* Prog = GetGameInstance()->GetSubsystem<UOCProgressionSubsystem>())
	{
		Prog->SetCompletedMilestones(D.Milestones);
	}
	if (UOCEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UOCEconomySubsystem>())
	{
		FOCWallet W;
		W.Money = D.Money;
		W.TotalEarned = D.TotalEarned;
		Economy->SetWallet(W);
	}
	if (UOCWorldStateSubsystem* WS = World->GetSubsystem<UOCWorldStateSubsystem>())
	{
		WS->SetTimeOfDay(D.Hour);
	}
	// On foot at the saved spot, with his car beside him.
	if (IOCDrivable* Car = Cast<IOCDrivable>(PC->GetPawn()))
	{
		Car->EjectDriverTo(D.PlayerLocation + FVector(0.0, 0.0, 150.0));
	}
	if (AOCCharacter* Char = Cast<AOCCharacter>(PC->GetPawn()))
	{
		Char->Revive(D.PlayerLocation + FVector(0.0, 0.0, 100.0), D.PlayerRotation);
		if (D.AmmoReserve >= 0 && Char->GetWeapon())
		{
			Char->GetWeapon()->AddAmmo(D.AmmoReserve - Char->GetWeapon()->GetAmmoReserve());
		}
	}
	if (D.bHasVehicle)
	{
		if (UClass* Class = LoadClass<AOCVehicle>(nullptr, *D.VehicleClass))
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			const FVector Beside = D.PlayerLocation + D.PlayerRotation.RotateVector(FVector(0.0, 450.0, 150.0));
			if (AOCVehicle* V = World->SpawnActor<AOCVehicle>(Class, Beside, FRotator(0.f, D.PlayerRotation.Yaw, 0.f), SP))
			{
				if (D.VehiclePaint.R >= 0.f)
				{
					V->SetPaint(D.VehiclePaint, 0.f);
				}
			}
		}
	}
	PlaySecondsAtLoad = D.PlaySeconds;
	WorldSecondsAtLoad = World->GetTimeSeconds();
	LastMission = D.LastMission;
	UE_LOG(LogOpenCity, Log, TEXT("Save: loaded %s (%s)"), *Slot, *OCSave::Describe(D));
	return true;
}

void UOCSaveSubsystem::NewGame(UWorld* World)
{
	if (UOCMissionSubsystem* Missions = World->GetSubsystem<UOCMissionSubsystem>())
	{
		Missions->AbortMission(TEXT("new game"));
	}
	if (UOCWantedSubsystem* Wanted = World->GetSubsystem<UOCWantedSubsystem>())
	{
		Wanted->ClearHeat();
	}
	if (UOCProgressionSubsystem* Prog = GetGameInstance()->GetSubsystem<UOCProgressionSubsystem>())
	{
		Prog->ResetProgress();
	}
	if (UOCEconomySubsystem* Economy = GetGameInstance()->GetSubsystem<UOCEconomySubsystem>())
	{
		Economy->SetWallet(FOCWallet());
	}
	if (UOCWorldStateSubsystem* WS = World->GetSubsystem<UOCWorldStateSubsystem>())
	{
		WS->SetTimeOfDay(10.5f);
	}
	// Outside Santa Lucia, after the funeral: the first mission's ring is a few steps away.
	APlayerController* PC = World->GetFirstPlayerController();
	if (AOCCharacter* Char = PC ? Cast<AOCCharacter>(PC->GetPawn()) : nullptr)
	{
		Char->Revive(FOCRoadGraph::LayoutToWorld(722.0, 1209.8, 47.0) + FVector(0.0, 0.0, 120.0), FRotator(0.f, 180.f, 0.f));
		if (Char->GetWeapon())
		{
			Char->GetWeapon()->Equip(Char->GetWeapon()->GetEquippedWeapon());
		}
	}
	PlaySecondsAtLoad = 0.f;
	WorldSecondsAtLoad = World->GetTimeSeconds();
	LastMission.Reset();
	UE_LOG(LogOpenCity, Log, TEXT("Save: new game"));
}

#undef LOCTEXT_NAMESPACE
