#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "OCCombatSettings.generated.h"

class USkeletalMesh;
class UAnimSequence;
class UAnimInstance;

/** Health, armed NPCs and police response (M6/M7). Project Settings > Game > OpenCity Combat. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "OpenCity Combat"))
class OPENCITY_API UOCCombatSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	// ---- Player
	UPROPERTY(Config, EditAnywhere, Category = "Player", meta = (ClampMin = "1"))
	float PlayerHealth = 100.f;

	/** Health refills after this long without being hit (s)... */
	UPROPERTY(Config, EditAnywhere, Category = "Player", meta = (ClampMin = "0", Units = "s"))
	float RegenDelaySeconds = 6.f;

	/** ...at this rate... */
	UPROPERTY(Config, EditAnywhere, Category = "Player", meta = (ClampMin = "0"))
	float RegenPerSecond = 8.f;

	/** ...up to this fraction of full health. */
	UPROPERTY(Config, EditAnywhere, Category = "Player", meta = (ClampMin = "0", ClampMax = "1"))
	float RegenCap = 0.6f;

	/** Seconds on the ground before waking up at the hospital or the police station. */
	UPROPERTY(Config, EditAnywhere, Category = "Player", meta = (ClampMin = "0", Units = "s"))
	float RespawnDelaySeconds = 4.f;

	/** Money lost when wasted or busted (fraction of what you carry). */
	UPROPERTY(Config, EditAnywhere, Category = "Player", meta = (ClampMin = "0", ClampMax = "1"))
	float DownPenaltyFraction = 0.1f;

	/** Where you wake up (layout metres, x east / y north): Ospedale San Martino and the police HQ. */
	UPROPERTY(Config, EditAnywhere, Category = "Player")
	FVector2D HospitalLayoutM = FVector2D(447.0, 1486.0);

	UPROPERTY(Config, EditAnywhere, Category = "Player")
	FVector2D PoliceStationLayoutM = FVector2D(1124.0, 1010.0);

	// ---- Combatants (gang members, police)
	UPROPERTY(Config, EditAnywhere, Category = "Combatants", meta = (ClampMin = "1"))
	float CombatantHealth = 80.f;

	/** Damage per hit on the player (or the car the player is in). */
	UPROPERTY(Config, EditAnywhere, Category = "Combatants", meta = (ClampMin = "0"))
	float CombatantDamage = 6.f;

	UPROPERTY(Config, EditAnywhere, Category = "Combatants", meta = (ClampMin = "0.1", Units = "s"))
	float CombatantFireInterval = 1.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Combatants", meta = (Units = "m"))
	float EngageRangeM = 45.f;

	UPROPERTY(Config, EditAnywhere, Category = "Combatants", meta = (Units = "cm/s"))
	float CombatantRunSpeed = 420.f;

	/** Most combatants alive at once (missions + police share the pool). */
	UPROPERTY(Config, EditAnywhere, Category = "Combatants", meta = (ClampMin = "1"))
	int32 PoolSize = 20;

	UPROPERTY(Config, EditAnywhere, Category = "Art")
	TSoftObjectPtr<USkeletalMesh> MaleMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple")));

	UPROPERTY(Config, EditAnywhere, Category = "Art")
	TSoftObjectPtr<USkeletalMesh> FemaleMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple")));

	UPROPERTY(Config, EditAnywhere, Category = "Art")
	TSoftClassPtr<UAnimInstance> AnimClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed_C")));

	UPROPERTY(Config, EditAnywhere, Category = "Art")
	TArray<TSoftObjectPtr<UAnimSequence>> DeathAnims = {
		TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Front_01.MM_Death_Front_01"))),
		TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Back_01.MM_Death_Back_01"))),
		TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Left_01.MM_Death_Left_01"))),
		TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Right_01.MM_Death_Right_01"))) };

	// ---- Police (M7 response)
	/** Officers on foot around the player per wanted level 1..5. */
	UPROPERTY(Config, EditAnywhere, Category = "Police")
	TArray<int32> OfficersPerLevel = { 2, 4, 6, 8, 10 };

	/** Officers appear this far from the player, out of view (m). */
	UPROPERTY(Config, EditAnywhere, Category = "Police", meta = (Units = "m"))
	float PoliceSpawnMinM = 45.f;

	UPROPERTY(Config, EditAnywhere, Category = "Police", meta = (Units = "m"))
	float PoliceSpawnMaxM = 90.f;

	/** At wanted level 1, an officer this close for ArrestSeconds arrests you. */
	UPROPERTY(Config, EditAnywhere, Category = "Police", meta = (Units = "s"))
	float ArrestSeconds = 2.5f;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }
};
