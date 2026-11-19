#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Combat/OCCombatant.h"
#include "OCCombatSubsystem.generated.h"

/**
 * Armed NPCs (M6/M7): a fixed pool of AOCCombatant shared by missions and the police.
 *
 * Missions spawn named groups (SpawnGroup) and ask how many are still standing (CountAlive).
 * The police respond to the wanted level: OfficersPerLevel officers on foot appear out of view
 * around the player, keep the search alive while they can see him (UOCWantedSubsystem::
 * ReportSighting), arrest at level 1 and shoot from level 2. Runs on a 4 Hz timer; no Tick.
 */
UCLASS()
class OPENCITY_API UOCCombatSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static const FName PoliceGroup;

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Up to Count combatants of Faction on the ground within RadiusCm of Center; returns how many appeared. */
	int32 SpawnGroup(FName Group, EOCFaction Faction, const FVector& Center, int32 Count, float RadiusCm, const FString& DisplayName = FString());
	/** One named character (story NPC) at Where; nullptr if the pool is exhausted. */
	AOCCombatant* SpawnOne(FName Group, EOCFaction Faction, const FVector& Where, const FRotator& Facing, bool bFemale, const FString& DisplayName);
	int32 CountAlive(FName Group) const;
	int32 CountActive(FName Group) const;
	void DespawnGroup(FName Group);
	void DespawnAll();

	/** Police off the streets now (after being wasted or busted). */
	void StandDownPolice();

	FString DescribeStats() const;

private:
	void Update();
	void UpdatePolice(APawn* Player);
	bool FindGround(const FVector& Near, FVector& OutFeet) const;
	AOCCombatant* FreeCombatant() const;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AOCCombatant>> Pool;

	FTimerHandle UpdateTimer;
	double PoliceCooldownUntil = 0.0;
	bool bBustedSent = false;
};
