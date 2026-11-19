#pragma once

#include "CoreMinimal.h"
#include "Combat/OCCombatant.h"
#include "Game/OCDialogue.h"
#include "GameplayTagContainer.h"
#include "UObject/Object.h"
#include "OCObjective.generated.h"

struct FOCEvent;
class AOCVehicle;
class UOCMissionSubsystem;

/** Objective state. */
UENUM(BlueprintType)
enum class EOCObjectiveState : uint8
{
	Inactive,   // not yet started
	Active,     // player is working on it
	Succeeded,  // completed
	Failed,     // failed
};

/** Result of evaluating an objective. */
UENUM(BlueprintType)
enum class EOCObjectiveResult : uint8
{
	None,       // still in current state
	Succeed,    // transition to Succeeded
	Fail,       // transition to Failed
};

/** What an objective may look at when it is evaluated (filled by UOCMissionSubsystem; World is null in tests). */
struct FOCObjectiveContext
{
	bool bHasPlayer = false;
	FVector PlayerLocation = FVector::ZeroVector; // world cm (the possessed pawn: on foot or in a car)
	bool bPlayerInVehicle = false;
	int32 HeatLevel = 0;                          // wanted level 0..5
	UWorld* World = nullptr;
	UOCMissionSubsystem* Mission = nullptr;
};

/** A story character an objective brings into the scene (lives until the mission ends). */
USTRUCT(BlueprintType)
struct OPENCITY_API FOCMissionCharacter
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character")
	EOCFaction Faction = EOCFaction::Ally;

	/** World cm; zero = next to the player. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character")
	bool bFemale = false;

	/** Walks after the player (allies). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character")
	bool bFollowPlayer = false;

	/** The mission fails if this character dies. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character")
	bool bMustSurvive = false;
};

/**
 * One objective within a mission (M8): data-driven, instanced inside a UOCMissionData asset so each
 * mission sets its own places, counts and limits; UOCMissionSubsystem copies the templates when a
 * mission starts and runs the copies one at a time.
 *
 * Any objective can, when it starts: show dialogue, bring in story characters, spawn waves of
 * hostiles, set the wanted level and the hour. And it can fail on a time limit or on heat.
 */
UCLASS(Abstract, EditInlineNew, DefaultToInstanced, BlueprintType, CollapseCategories)
class OPENCITY_API UOCObjective : public UObject
{
	GENERATED_BODY()

public:
	/** Shown on the HUD. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	FText Description;

	/** Subtitles when this objective starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	TArray<FOCDialogueLine> Lines;

	/** Fail if not done within this many seconds of becoming active (0 = no limit). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Limits", meta = (ClampMin = "0", Units = "s"))
	float TimeLimitSeconds = 0.f;

	/** Fail as soon as the wanted level reaches this (0 = police don't matter). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Limits", meta = (ClampMin = "0", ClampMax = "5"))
	int32 FailAtHeatLevel = 0;

	/** Hostiles appearing when this objective starts (0 = none), around HostileSpawnAt. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hostiles", meta = (ClampMin = "0"))
	int32 HostileCount = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hostiles")
	EOCFaction HostileFaction = EOCFaction::Gang;

	/** World cm; zero = around the player. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hostiles")
	FVector HostileSpawnAt = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hostiles", meta = (ClampMin = "0", Units = "cm"))
	float HostileSpawnRadiusCm = 1500.f;

	/** Waves: when a wave is down, the next comes (Survive keeps topping up until time runs out). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hostiles", meta = (ClampMin = "1"))
	int32 HostileWaves = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hostiles")
	FString HostileName = TEXT("Salvi's men");

	/** Story characters brought in when this objective starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scene")
	TArray<FOCMissionCharacter> Characters;

	/** Wanted level forced when this objective starts (-1 = leave it). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scene", meta = (ClampMin = "-1", ClampMax = "5"))
	int32 SetHeatOnStart = -1;

	/** A car (coupe, offroad) parked beside the player when this objective starts; it stays his. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scene")
	FString PlayerVehicle;

	/** Hour of day set when this objective starts (-1 = leave it). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scene", meta = (ClampMin = "-1", ClampMax = "24"))
	float SetHourOnStart = -1.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Objective")
	EOCObjectiveState State = EOCObjectiveState::Inactive;

	/** Seconds since Activate (driven by Advance). */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Objective")
	float ActiveSeconds = 0.f;

	/** Combat group this objective's hostiles belong to (set by the mission subsystem). */
	FName Group;

	void Activate();
	void Succeed();
	void Fail();
	/** Back to inactive with progress cleared (restart). */
	void Reset();

	/** Bring in what this objective needs (hostiles, characters, cars). World may be null (tests). */
	virtual void Start(const FOCObjectiveContext& Ctx);
	/** Clean up what only this objective needed (cars). Hostiles and characters stay until the mission ends. */
	virtual void End(const FOCObjectiveContext& Ctx) {}

	/** Advance time and decide: limits first, then the subclass rule. Applies the transition. */
	EOCObjectiveResult Advance(float DeltaSeconds, const FOCObjectiveContext& Ctx);

	/** A gameplay event while active (kills for Eliminate). */
	virtual void OnEvent(const FOCEvent& Ev) {}

	bool IsActive() const { return State == EOCObjectiveState::Active; }
	bool IsComplete() const { return State == EOCObjectiveState::Succeeded; }
	bool IsFailed() const { return State == EOCObjectiveState::Failed; }

	/** Why the last failure happened (log / HUD). */
	const FString& GetFailReason() const { return FailReason; }
	/** Where the HUD's waypoint should point now (zero = nowhere). */
	virtual FVector GetWaypoint() const { return HostileCount > 0 ? HostileSpawnAt : FVector::ZeroVector; }

protected:
	/** The objective's own rule; called only while active. */
	virtual EOCObjectiveResult Evaluate(const FOCObjectiveContext& Ctx) { return EOCObjectiveResult::None; }
	/** Clear subclass progress on Reset. */
	virtual void ResetProgress() {}

	/** Hostiles left standing in this objective's group (0 without a world). */
	int32 HostilesAlive(const FOCObjectiveContext& Ctx) const;
	/** Spawn the next wave if one is due; true while waves remain to be fought. */
	bool TopUpWaves(const FOCObjectiveContext& Ctx);

	FString FailReason;
	int32 WavesSpawned = 0;
	float StepSeconds = 0.f;   // this Advance's delta, for timers in Evaluate
	bool bHostilesPending = false;
};

/** Get to a place: succeeds when the player is within Radius of Location (any vehicle or on foot). */
UCLASS(meta = (DisplayName = "Reach"))
class OPENCITY_API UOCObjectiveReach : public UOCObjective
{
	GENERATED_BODY()

public:
	/** World location (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	FVector Location = FVector::ZeroVector;

	/** Horizontal radius (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective", meta = (ClampMin = "100", Units = "cm"))
	float RadiusCm = 1500.f;

	/** How far above or below Location still counts (cm): a bridge over the spot doesn't. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective", meta = (ClampMin = "100", Units = "cm"))
	float HeightToleranceCm = 1500.f;

	/** Must arrive on foot (sneaking in), or in a vehicle (driving someone home). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	bool bOnFoot = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	bool bInVehicle = false;

	/** Every following ally must be within 15 m too. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	bool bBringAllies = false;

	virtual FVector GetWaypoint() const override { return Location; }

protected:
	virtual EOCObjectiveResult Evaluate(const FOCObjectiveContext& Ctx) override;
};

/** Take people down: the objective's hostiles (all waves), or else KillCount player kills near Location. */
UCLASS(meta = (DisplayName = "Eliminate"))
class OPENCITY_API UOCObjectiveEliminate : public UOCObjective
{
	GENERATED_BODY()

public:
	/** Used when the objective spawns no hostiles of its own. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective", meta = (ClampMin = "1"))
	int32 KillCount = 1;

	/** Where kills count (cm); RadiusCm 0 = anywhere. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective", meta = (ClampMin = "0", Units = "cm"))
	float RadiusCm = 0.f;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Objective")
	int32 Kills = 0;

	virtual void OnEvent(const FOCEvent& Ev) override;
	virtual FVector GetWaypoint() const override { return HostileCount > 0 ? HostileSpawnAt : Location; }

protected:
	virtual EOCObjectiveResult Evaluate(const FOCObjectiveContext& Ctx) override;
	virtual void ResetProgress() override { Kills = 0; }
};

/** Hold out: succeeds after DurationSeconds active; hostile waves keep coming until then. */
UCLASS(meta = (DisplayName = "Survive"))
class OPENCITY_API UOCObjectiveSurvive : public UOCObjective
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective", meta = (ClampMin = "0", Units = "s"))
	float DurationSeconds = 10.f;

	/** Stay within this of Location while holding out (0 = anywhere); leaving fails. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Objective", meta = (ClampMin = "0", Units = "cm"))
	float StayWithinCm = 0.f;

	virtual FVector GetWaypoint() const override { return Location; }

protected:
	virtual EOCObjectiveResult Evaluate(const FOCObjectiveContext& Ctx) override;
};

/** Shake the police: succeeds while the wanted level is 0 (put it after the objective that draws heat). */
UCLASS(meta = (DisplayName = "Lose Heat"))
class OPENCITY_API UOCObjectiveLoseHeat : public UOCObjective
{
	GENERATED_BODY()

protected:
	virtual EOCObjectiveResult Evaluate(const FOCObjectiveContext& Ctx) override;
};

/**
 * A car on the road the player must deal with. Chase: stop it (wreck it, or stay on its bumper for
 * CatchSeconds) before it reaches TargetEnd. Tail: follow it to TargetEnd without getting closer than
 * TooCloseCm for SpottedSeconds or further than LoseCm for LoseSeconds.
 */
UCLASS(meta = (DisplayName = "Chase / Tail"))
class OPENCITY_API UOCObjectiveChase : public UOCObjective
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target")
	bool bTail = false;

	/** World cm (snapped to the nearest open road). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target")
	FVector TargetStart = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target")
	FVector TargetEnd = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target", meta = (Units = "km/h"))
	float TargetSpeedKmh = 80.f;

	/** coupe, offroad (BP_OCVehicle_<Name>). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target")
	FString VehicleName = TEXT("Coupe");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target", meta = (Units = "cm"))
	float CatchCm = 1200.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target", meta = (Units = "s"))
	float CatchSeconds = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target", meta = (Units = "cm"))
	float TooCloseCm = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target", meta = (Units = "s"))
	float SpottedSeconds = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target", meta = (Units = "cm"))
	float LoseCm = 25000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Target", meta = (Units = "s"))
	float LoseSeconds = 12.f;

	virtual void Start(const FOCObjectiveContext& Ctx) override;
	virtual void End(const FOCObjectiveContext& Ctx) override;
	virtual FVector GetWaypoint() const override;

protected:
	virtual EOCObjectiveResult Evaluate(const FOCObjectiveContext& Ctx) override;
	virtual void ResetProgress() override { CloseFor = FarFor = 0.f; RetryIn = 0.f; }
	void SpawnTarget(const FOCObjectiveContext& Ctx);
	float RetryIn = 0.f;

	TWeakObjectPtr<AOCVehicle> Target;
	float CloseFor = 0.f;
	float FarFor = 0.f;
};

/** Get away from a car that hunts you (rammers, a tail): succeeds once EscapeCm away for EscapeSeconds. */
UCLASS(meta = (DisplayName = "Escape Pursuer"))
class OPENCITY_API UOCObjectiveEscape : public UOCObjective
{
	GENERATED_BODY()

public:
	/** Where the pursuer appears (world cm; zero = 60 m behind the player). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pursuer")
	FVector PursuerStart = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pursuer", meta = (Units = "km/h"))
	float PursuerSpeedKmh = 75.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pursuer")
	FString VehicleName = TEXT("Coupe");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pursuer", meta = (Units = "cm"))
	float EscapeCm = 20000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pursuer", meta = (Units = "s"))
	float EscapeSeconds = 6.f;

	virtual void Start(const FOCObjectiveContext& Ctx) override;
	virtual void End(const FOCObjectiveContext& Ctx) override;

protected:
	virtual EOCObjectiveResult Evaluate(const FOCObjectiveContext& Ctx) override;
	virtual void ResetProgress() override { AwayFor = 0.f; RerouteIn = 0.f; }
	void SpawnPursuer(const FOCObjectiveContext& Ctx);

	TWeakObjectPtr<AOCVehicle> Pursuer;
	float AwayFor = 0.f;
	float RerouteIn = 0.f;
};

/** One way out of a choice. */
USTRUCT(BlueprintType)
struct OPENCITY_API FOCChoiceOption
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Choice")
	FText Label;

	/** Walk here to choose (world cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Choice")
	FVector Location = FVector::ZeroVector;

	/** Story milestone recorded for this choice (e.g. Story.Ending.Revenge). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Choice")
	FGameplayTag Milestone;
};

/** A decision made by walking up to one of two places (the ending: Dario, or Mancuso's car). */
UCLASS(meta = (DisplayName = "Choice"))
class OPENCITY_API UOCObjectiveChoice : public UOCObjective
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Choice")
	FOCChoiceOption OptionA;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Choice")
	FOCChoiceOption OptionB;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Choice", meta = (Units = "cm"))
	float RadiusCm = 350.f;

	/** 0 = A, 1 = B, -1 = not yet. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Choice")
	int32 Chosen = -1;

	virtual FVector GetWaypoint() const override { return OptionA.Location; }

protected:
	virtual EOCObjectiveResult Evaluate(const FOCObjectiveContext& Ctx) override;
	virtual void ResetProgress() override { Chosen = -1; }
};
