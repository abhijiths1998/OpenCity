#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "OCSaveData.generated.h"

/**
 * Everything a save slot keeps (M10): where the player is, the hour, story progress (which opens
 * areas), money, ammo, and the car he was driving. Versioned: OCSave::Upgrade brings an older save
 * up to date or refuses it cleanly (tests: OpenCity.Core.Save).
 */
USTRUCT()
struct OPENCITYCORE_API FOCSaveData
{
	GENERATED_BODY()

	UPROPERTY() int32 Version = 0;
	UPROPERTY() FDateTime SavedAt;
	UPROPERTY() float PlaySeconds = 0.f;

	UPROPERTY() FVector PlayerLocation = FVector::ZeroVector;
	UPROPERTY() FRotator PlayerRotation = FRotator::ZeroRotator;
	UPROPERTY() float Hour = 13.f;

	UPROPERTY() FGameplayTagContainer Milestones;
	UPROPERTY() int32 MissionsCompleted = 0;
	UPROPERTY() FString LastMission;

	UPROPERTY() int64 Money = 0;
	UPROPERTY() int64 TotalEarned = 0;
	/** Spare rounds for the pistol (-1 = the weapon's starting reserve). */
	UPROPERTY() int32 AmmoReserve = -1;

	/** The car the player was in (or last left), put back beside him on load. */
	UPROPERTY() bool bHasVehicle = false;
	UPROPERTY() FString VehicleClass;
	UPROPERTY() FLinearColor VehiclePaint = FLinearColor::White;
};

namespace OCSave
{
	/** 1: first release format. Bump it when FOCSaveData changes, and add the step to Upgrade. */
	constexpr int32 CurrentVersion = 1;

	enum class EUpgrade : uint8
	{
		Ok,          // current (or brought up to date)
		TooOld,      // older than any version we can read
		TooNew,      // written by a newer build
	};

	/** Bring Data up to CurrentVersion in place, or say why it can't be. */
	inline EUpgrade Upgrade(FOCSaveData& Data)
	{
		if (Data.Version > CurrentVersion) return EUpgrade::TooNew;
		if (Data.Version < 1) return EUpgrade::TooOld;
		// Future steps go here: if (Data.Version == 1) { ...; Data.Version = 2; }
		return EUpgrade::Ok;
	}

	/** Short human description for a slot list: "Mission 7 La Fornace · 12,500 EUR · 2h 14m". */
	inline FString Describe(const FOCSaveData& Data)
	{
		const int32 Minutes = FMath::FloorToInt32(Data.PlaySeconds / 60.f);
		return FString::Printf(TEXT("%s - %d missions - %lld EUR - %dh %02dm"),
			Data.LastMission.IsEmpty() ? TEXT("Prologue") : *Data.LastMission, Data.MissionsCompleted, Data.Money, Minutes / 60, Minutes % 60);
	}
}
