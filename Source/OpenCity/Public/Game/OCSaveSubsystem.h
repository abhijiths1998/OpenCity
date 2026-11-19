#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Save/OCSaveData.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OCSaveSubsystem.generated.h"

/** The save file: one FOCSaveData per slot. */
UCLASS()
class OPENCITY_API UOCSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	FOCSaveData Data;
};

/**
 * Save and load (M10). Slots "Slot1".."Slot3" plus "Autosave" (after every mission passed).
 * Saving is refused during a mission or while wanted. Loading puts the player, the hour, story
 * progress (and with it the open areas), money, ammo and his car back. Old or newer save
 * versions are refused cleanly (OCSave::Upgrade).
 */
UCLASS()
class OPENCITY_API UOCSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static const TCHAR* AutosaveSlot;
	static TArray<FString> ManualSlots();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Why saving isn't possible now (empty = it is). */
	FText CanSave(const UWorld* World) const;
	bool Save(const UWorld* World, const FString& Slot);
	bool Load(UWorld* World, const FString& Slot, FText& OutError);
	bool HasSave(const FString& Slot) const;
	/** Slot description for menus (empty slot: "Empty"). */
	FString DescribeSlot(const FString& Slot) const;
	/** The most recently written slot (for Continue); empty if there are none. */
	FString NewestSlot() const;

	/** A fresh game: no progress, no money, the player at the start. */
	void NewGame(UWorld* World);

	float GetPlaySeconds(const UWorld* World) const;

private:
	bool ReadSlot(const FString& Slot, FOCSaveData& Out) const;
	void HandleMissionEnded(UWorld* World);

	float PlaySecondsAtLoad = 0.f;
	double WorldSecondsAtLoad = 0.0;
	FString LastMission;
};
