#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DeveloperSettings.h"
#include "Game/OCDialogue.h"
#include "GameplayTags.h"
#include "Missions/OCObjective.h"
#include "OCMissionData.generated.h"

/** One mission objective entry in a mission definition. */
USTRUCT(BlueprintType)
struct OPENCITY_API FOCMissionObjective
{
	GENERATED_BODY()

	/** The objective with its settings (Reach, Eliminate, Survive, Lose Heat, Chase / Tail, Escape, Choice). */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Objective")
	TObjectPtr<UOCObjective> Objective;

	/** Overrides the objective's own description. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	FText DisplayOverride;

	/** A required objective failing fails the mission; an optional one is skipped. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	bool bRequired = true;
};

/** How a mission ends. */
UENUM(BlueprintType)
enum class EOCMissionOutcome : uint8
{
	None,
	Succeeded,
	Failed,
};

/** Data asset defining one mission: where it starts, objectives in order, checkpoint, reward, unlocks.
 *  Authored entirely as data (OCMilestone -steps=m8 or the editor); no C++ per mission.
 */
UCLASS(BlueprintType)
class OPENCITY_API UOCMissionData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "Info")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, Category = "Info")
	FText Description;

	/** "Prologue", "Act 1: Coming Home", ... (shown with the title). */
	UPROPERTY(EditDefaultsOnly, Category = "Info")
	FText Chapter;

	/** Position in the campaign (1..20). */
	UPROPERTY(EditDefaultsOnly, Category = "Info", meta = (ClampMin = "0"))
	int32 StoryIndex = 0;

	/** Offered (a marker in the world) once this milestone is complete; empty = from the start. */
	UPROPERTY(EditDefaultsOnly, Category = "Start")
	FGameplayTag RequiredMilestone;

	/** Where the mission marker stands (world cm); walking or driving into it starts the mission. */
	UPROPERTY(EditDefaultsOnly, Category = "Start")
	FVector StartLocation = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, Category = "Start", meta = (Units = "cm"))
	float StartRadiusCm = 600.f;

	UPROPERTY(EditDefaultsOnly, Category = "Story")
	TArray<FOCDialogueLine> IntroLines;

	UPROPERTY(EditDefaultsOnly, Category = "Story")
	TArray<FOCDialogueLine> OutroLines;

	/** Story milestone completed when this mission succeeds (e.g. Story.Mission.Funerale). Areas and
	 *  gates open from it through DA_AreaUnlocks. */
	UPROPERTY(EditDefaultsOnly, Category = "Progression")
	FGameplayTag CompletesMilestone;

	/** Milestones completed as soon as the mission starts: gates that open *for* it (La Cava opens the pass road). */
	UPROPERTY(EditDefaultsOnly, Category = "Progression")
	TArray<FGameplayTag> StartMilestones;

	/** More milestones completed on success (e.g. Story.Act2.Start). */
	UPROPERTY(EditDefaultsOnly, Category = "Progression")
	TArray<FGameplayTag> ExtraMilestones;

	/** Areas this mission opens (informational: DA_AreaUnlocks is the authority; a test checks they agree). */
	UPROPERTY(EditDefaultsOnly, Category = "Progression")
	TArray<FGameplayTag> UnlocksAreas;

	/** Euros paid on success. */
	UPROPERTY(EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 Reward = 0;

	/** Objectives, played one after another. */
	UPROPERTY(EditDefaultsOnly, Category = "Objectives")
	TArray<FOCMissionObjective> Objectives;

	/** Once this objective becomes active it is the checkpoint: a retry after failing resumes here. */
	UPROPERTY(EditDefaultsOnly, Category = "Objectives", meta = (ClampMin = "0"))
	int32 CheckpointObjectiveIndex = 0;
};

/** Every mission of the campaign, in story order. */
UCLASS(BlueprintType)
class OPENCITY_API UOCMissionCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "Missions")
	TArray<TObjectPtr<UOCMissionData>> Missions;
};

/** Project Settings > Game > OpenCity Missions. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "OpenCity Missions"))
class OPENCITY_API UOCMissionSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category = "Missions")
	TSoftObjectPtr<UOCMissionCatalog> Catalog = TSoftObjectPtr<UOCMissionCatalog>(FSoftObjectPath(TEXT("/Game/Missions/DA_MissionCatalog.DA_MissionCatalog")));

	virtual FName GetCategoryName() const override { return TEXT("Game"); }
};
