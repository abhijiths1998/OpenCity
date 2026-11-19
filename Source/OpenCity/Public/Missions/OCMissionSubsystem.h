#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Missions/OCObjective.h"
#include "Missions/OCMissionData.h"
#include "OCMissionSubsystem.generated.h"

class AOCCombatant;
class AOCMissionMarker;
class AOCVehicle;
class UOCEventSubsystem;

/**
 * The campaign (M8): offers the next missions as markers in the world (UOCMissionCatalog, story
 * order by milestones), runs the active one, and decides its outcome.
 *
 * A running mission copies its objective templates and runs them one at a time. All required
 * objectives done = success: the story milestone(s), the reward, the outro. A required objective
 * failing, a must-survive character dying, or the player going down = failed; RetryFromCheckpoint
 * resumes at the checkpoint if it was reached. Hostiles, characters and cars a mission brought
 * are cleared when it ends.
 */
UCLASS()
class OPENCITY_API UOCMissionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	DECLARE_MULTICAST_DELEGATE_TwoParams(FOCOnMissionEnded, const UOCMissionData* /*Mission*/, EOCMissionOutcome /*Outcome*/);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOCOnObjectiveChanged, const UOCMissionData* /*Mission*/, int32 /*ObjectiveIndex*/);

	/** Start a mission (ignored while another is running). Returns whether it started. */
	bool StartMission(UOCMissionData* Mission);

	/** Give up the current mission (counts as failed). */
	void AbortMission(const TCHAR* Why = TEXT("aborted"));

	/** After a failure: resume from the checkpoint if it was reached, else from the start. */
	bool RetryFromCheckpoint();

	/** Dev/debug: succeed every remaining objective now (same path as playing it out). */
	void ForceComplete();

	/** Advance objectives by DeltaSeconds now (Tick does this every frame; tests call it directly). */
	void Step(float DeltaSeconds, const FOCObjectiveContext& Ctx);

	UOCMissionData* GetActiveMission() const { return ActiveMission; }
	EOCMissionOutcome GetOutcome() const { return Outcome; }
	bool IsMissionActive() const { return ActiveMission != nullptr && Outcome == EOCMissionOutcome::None; }
	int32 GetCurrentObjectiveIndex() const { return Current; }
	const UOCObjective* GetCurrentObjective() const { return Objectives.IsValidIndex(Current) ? Objectives[Current].Get() : nullptr; }
	FString Describe() const;

	/** The campaign in story order (empty without a catalog). */
	const TArray<UOCMissionData*>& GetCampaign() const { return Campaign; }
	/** Missions offered right now (prerequisite done, not yet completed). */
	TArray<UOCMissionData*> GetAvailableMissions() const;
	bool IsCompleted(const UOCMissionData* Mission) const;
	/** Find a mission by asset or display name (dev commands, menus). */
	UOCMissionData* FindMission(const FString& Name) const;

	// ---- Called by objectives
	AOCCombatant* SpawnCharacter(const FOCMissionCharacter& C, FName Group, const FVector& NearPlayer);
	void NoteGroup(FName Group);
	/** Every following ally within RadiusCm of Location. */
	bool AlliesNear(const FVector& Location, float RadiusCm) const;
	/** A car on the nearest open road at From, facing toward Toward; removed when the mission ends. */
	AOCVehicle* SpawnMissionVehicle(const FString& Name, const FVector& From, const FVector& Toward);
	/** A car for the player beside him (kept after the mission). */
	AOCVehicle* SpawnPlayerVehicle(const FString& Name, const FVector& NearPlayer);

	FOCOnMissionEnded OnMissionEnded;
	FOCOnObjectiveChanged OnObjectiveChanged;

private:
	void ActivateObjective(int32 Index);
	void Finish(EOCMissionOutcome InOutcome, const FString& Why);
	void CleanUpScene();
	FOCObjectiveContext GatherContext();
	void UpdateMarkers();

	UPROPERTY(Transient)
	TObjectPtr<UOCMissionData> ActiveMission;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UOCObjective>> Objectives;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UOCMissionData>> CampaignRefs;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AOCMissionMarker>> Markers;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AOCVehicle>> MissionVehicles;

	TArray<UOCMissionData*> Campaign;
	TArray<bool> Required;
	TArray<FName> Groups;
	struct FCast { TWeakObjectPtr<AOCCombatant> Actor; bool bMustSurvive = false; bool bFollow = false; FString Name; };
	TArray<FCast> CastMembers;
	int32 Current = INDEX_NONE;
	bool bCheckpointReached = false;
	EOCMissionOutcome Outcome = EOCMissionOutcome::None;
	TWeakObjectPtr<UOCEventSubsystem> Events;
	FTimerHandle MarkerTimer;
};
