#include "Missions/OCMissionSubsystem.h"

#include "Combat/OCCombatSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Events/OCEventSubsystem.h"
#include "Game/OCEconomySubsystem.h"
#include "Game/OCGameFlowSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Missions/OCMissionMarker.h"
#include "OCLog.h"
#include "Progression/OCProgressionSubsystem.h"
#include "TimerManager.h"
#include "UObject/UObjectGlobals.h"
#include "Vehicles/OCDrivable.h"
#include "Vehicles/OCVehicle.h"
#include "Vehicles/OCAutopilotComponent.h"
#include "Vehicles/OCRouteFollower.h"
#include "Engine/OverlapResult.h"
#include "Wanted/OCWantedSubsystem.h"

#define LOCTEXT_NAMESPACE "OCMissions"

namespace OCMissions
{
	constexpr float MarkerInterval = 0.5f;

	UOCProgressionSubsystem* Progression(const UWorld* World)
	{
		const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UOCProgressionSubsystem>() : nullptr;
	}
}

bool UOCMissionSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

TStatId UOCMissionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UOCMissionSubsystem, STATGROUP_Tickables);
}

void UOCMissionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Events = InWorld.GetSubsystem<UOCEventSubsystem>();
	if (Events.IsValid())
	{
		// Objectives that count things (kills) hear about them here.
		for (const FGameplayTag& Tag : { OCEventTags::Murder(), OCEventTags::Assault(), OCEventTags::Gunshot() })
		{
			Events->Subscribe(Tag, this, [this](const FOCEvent& Ev)
			{
				if (IsMissionActive() && Objectives.IsValidIndex(Current) && Objectives[Current])
				{
					Objectives[Current]->OnEvent(Ev);
				}
			});
		}
	}

	// The campaign, in story order, with one marker per mission.
	if (UOCMissionCatalog* Catalog = GetDefault<UOCMissionSettings>()->Catalog.LoadSynchronous())
	{
		for (UOCMissionData* M : Catalog->Missions)
		{
			if (M)
			{
				CampaignRefs.Add(M);
			}
		}
		CampaignRefs.Sort([](const UOCMissionData& A, const UOCMissionData& B) { return A.StoryIndex < B.StoryIndex; });
		for (UOCMissionData* M : CampaignRefs)
		{
			Campaign.Add(M);
		}
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	for (int32 i = 0; i < Campaign.Num(); ++i)
	{
		if (AOCMissionMarker* Marker = InWorld.SpawnActor<AOCMissionMarker>(FVector(0.0, 0.0, -30000.0), FRotator::ZeroRotator, Params))
		{
			Markers.Add(Marker);
		}
	}
	InWorld.GetTimerManager().SetTimer(MarkerTimer, FTimerDelegate::CreateUObject(this, &UOCMissionSubsystem::UpdateMarkers),
		OCMissions::MarkerInterval, true);
	UE_LOG(LogOpenCity, Log, TEXT("Missions: campaign of %d"), Campaign.Num());
}

void UOCMissionSubsystem::Deinitialize()
{
	if (Events.IsValid())
	{
		Events->Unsubscribe(this);
	}
	Super::Deinitialize();
}

void UOCMissionSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (IsMissionActive())
	{
		Step(DeltaTime, GatherContext());
	}
}

FOCObjectiveContext UOCMissionSubsystem::GatherContext()
{
	FOCObjectiveContext Ctx;
	UWorld* World = GetWorld();
	Ctx.World = World;
	Ctx.Mission = this;
	if (const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr)
	{
		if (const APawn* Pawn = PC->GetPawn())
		{
			Ctx.bHasPlayer = true;
			Ctx.PlayerLocation = Pawn->GetActorLocation();
			Ctx.bPlayerInVehicle = Cast<IOCDrivable>(Pawn) != nullptr;
		}
	}
	if (const UOCWantedSubsystem* Wanted = World ? World->GetSubsystem<UOCWantedSubsystem>() : nullptr)
	{
		Ctx.HeatLevel = (int32)Wanted->GetHeatLevel();
	}
	return Ctx;
}

// ---- Campaign and markers --------------------------------------------------------------------

bool UOCMissionSubsystem::IsCompleted(const UOCMissionData* Mission) const
{
	const UOCProgressionSubsystem* Prog = OCMissions::Progression(GetWorld());
	return Mission && Prog && Mission->CompletesMilestone.IsValid() && Prog->IsMilestoneComplete(Mission->CompletesMilestone);
}

TArray<UOCMissionData*> UOCMissionSubsystem::GetAvailableMissions() const
{
	TArray<UOCMissionData*> Out;
	const UOCProgressionSubsystem* Prog = OCMissions::Progression(GetWorld());
	for (UOCMissionData* M : Campaign)
	{
		const bool bUnlocked = !M->RequiredMilestone.IsValid() || (Prog && Prog->IsMilestoneComplete(M->RequiredMilestone));
		if (bUnlocked && !IsCompleted(M))
		{
			Out.Add(M);
		}
	}
	return Out;
}

UOCMissionData* UOCMissionSubsystem::FindMission(const FString& Name) const
{
	for (UOCMissionData* M : Campaign)
	{
		if (M->GetName().Contains(Name) || M->DisplayName.ToString().Replace(TEXT(" "), TEXT("")).Equals(Name.Replace(TEXT(" "), TEXT("")), ESearchCase::IgnoreCase))
		{
			return M;
		}
	}
	return nullptr;
}

void UOCMissionSubsystem::UpdateMarkers()
{
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const UOCGameFlowSubsystem* Flow = World ? World->GetSubsystem<UOCGameFlowSubsystem>() : nullptr;
	const TArray<UOCMissionData*> Available = GetAvailableMissions();

	for (int32 i = 0; i < Campaign.Num() && i < Markers.Num(); ++i)
	{
		UOCMissionData* M = Campaign[i];
		AOCMissionMarker* Marker = Markers[i];
		const bool bOffer = !IsMissionActive() && Available.Contains(M) && !M->StartLocation.IsNearlyZero();
		if (!bOffer)
		{
			if (Marker->IsShown()) Marker->Hide();
			continue;
		}
		if (!Marker->IsShown())
		{
			// Stand it on the ground once that part of the world is loaded.
			FHitResult Hit;
			FCollisionObjectQueryParams Objects(ECC_WorldStatic);
			if (World->LineTraceSingleByObjectType(Hit, M->StartLocation + FVector(0.0, 0.0, 3000.0), M->StartLocation - FVector(0.0, 0.0, 3000.0), Objects))
			{
				Marker->Show(M, Hit.ImpactPoint, M->StartRadiusCm);
				// Reappearing under the player (after a failure) doesn't restart it: he has to step out and back in.
				if (Pawn && FVector::DistSquared2D(Pawn->GetActorLocation(), Hit.ImpactPoint) < FMath::Square(M->StartRadiusCm + 300.f))
				{
					Marker->bArmed = false;
				}
			}
			continue;
		}
		if (!Pawn || (Flow && Flow->IsPlayerDown()))
		{
			continue;
		}
		const bool bInside = FVector::DistSquared2D(Pawn->GetActorLocation(), Marker->GetActorLocation()) < FMath::Square(M->StartRadiusCm)
			&& FMath::Abs(Pawn->GetActorLocation().Z - Marker->GetActorLocation().Z) < 600.0;
		if (!bInside)
		{
			Marker->bArmed = true;
		}
		else if (Marker->bArmed)
		{
			Marker->bArmed = false;
			StartMission(M);
		}
	}
}

// ---- Running a mission -----------------------------------------------------------------------

bool UOCMissionSubsystem::StartMission(UOCMissionData* Mission)
{
	if (!Mission || IsMissionActive())
	{
		return false;
	}
	CleanUpScene();
	ActiveMission = Mission;
	Outcome = EOCMissionOutcome::None;
	bCheckpointReached = false;
	Objectives.Reset();
	Required.Reset();
	for (const FOCMissionObjective& Entry : Mission->Objectives)
	{
		if (!Entry.Objective)
		{
			UE_LOG(LogOpenCity, Warning, TEXT("Mission %s: objective %d has no settings, skipped"),
				*Mission->GetName(), Objectives.Num());
			continue;
		}
		// Each run gets its own copy, so the asset's templates never carry play state.
		UOCObjective* Obj = DuplicateObject<UOCObjective>(Entry.Objective, this);
		Obj->Reset();
		Obj->Group = FName(*FString::Printf(TEXT("M%d_%d"), Mission->StoryIndex, Objectives.Num()));
		if (!Entry.DisplayOverride.IsEmpty())
		{
			Obj->Description = Entry.DisplayOverride;
		}
		Objectives.Add(Obj);
		Required.Add(Entry.bRequired);
	}
	if (Objectives.IsEmpty())
	{
		UE_LOG(LogOpenCity, Warning, TEXT("Mission %s has no objectives"), *Mission->GetName());
		ActiveMission = nullptr;
		return false;
	}
	UE_LOG(LogOpenCity, Log, TEXT("Mission: started %s (%d objectives)"), *Mission->GetName(), Objectives.Num());
	if (UOCProgressionSubsystem* Prog = OCMissions::Progression(GetWorld()))
	{
		for (const FGameplayTag& Tag : Mission->StartMilestones)
		{
			Prog->CompleteMilestone(Tag);
		}
	}
	if (UWorld* World = GetWorld())
	{
		if (UOCGameFlowSubsystem* Flow = World->GetSubsystem<UOCGameFlowSubsystem>())
		{
			Flow->ShowBigMessage(Mission->DisplayName, Mission->Chapter, 3.5f);
			Flow->ClearLines();
			Flow->ShowLines(Mission->IntroLines);
		}
	}
	ActivateObjective(0);
	return true;
}

void UOCMissionSubsystem::ActivateObjective(int32 Index)
{
	Current = Index;
	if (!Objectives.IsValidIndex(Index))
	{
		return;
	}
	if (ActiveMission && Index >= ActiveMission->CheckpointObjectiveIndex)
	{
		bCheckpointReached = true;
	}
	Objectives[Index]->Activate();
	UE_LOG(LogOpenCity, Log, TEXT("Mission: objective %d/%d: %s"), Index + 1, Objectives.Num(),
		*Objectives[Index]->Description.ToString());
	const FOCObjectiveContext Ctx = GatherContext();
	if (Ctx.World)
	{
		Objectives[Index]->Start(Ctx);
	}
	OnObjectiveChanged.Broadcast(ActiveMission, Index);
}

void UOCMissionSubsystem::Step(float DeltaSeconds, const FOCObjectiveContext& Ctx)
{
	// A character the mission needs is dead: that is the end of it.
	for (const FCast& C : CastMembers)
	{
		if (C.bMustSurvive && (!C.Actor.IsValid() || C.Actor->IsDead()))
		{
			Finish(EOCMissionOutcome::Failed, FString::Printf(TEXT("%s died"), *C.Name));
			return;
		}
	}
	// Several objectives can complete in one step (e.g. already standing at the next Reach spot).
	for (int32 Guard = 0; IsMissionActive() && Objectives.IsValidIndex(Current) && Guard < Objectives.Num(); ++Guard)
	{
		UOCObjective* Obj = Objectives[Current];
		const EOCObjectiveResult Result = Obj->Advance(Guard == 0 ? DeltaSeconds : 0.f, Ctx);
		if (Result == EOCObjectiveResult::None)
		{
			return;
		}
		Obj->End(Ctx);
		if (Result == EOCObjectiveResult::Fail && Required[Current])
		{
			UE_LOG(LogOpenCity, Log, TEXT("Mission: objective %d failed"), Current + 1);
			Finish(EOCMissionOutcome::Failed, Obj->GetFailReason().IsEmpty() ? FString(TEXT("objective failed")) : Obj->GetFailReason());
			return;
		}
		// Succeeded, or an optional objective failed: move on.
		if (Current + 1 >= Objectives.Num())
		{
			Finish(EOCMissionOutcome::Succeeded, TEXT("all objectives done"));
			return;
		}
		ActivateObjective(Current + 1);
	}
}

void UOCMissionSubsystem::Finish(EOCMissionOutcome InOutcome, const FString& Why)
{
	Outcome = InOutcome;
	UWorld* World = GetWorld();
	UE_LOG(LogOpenCity, Log, TEXT("Mission: %s %s (%s)"), *GetNameSafe(ActiveMission),
		InOutcome == EOCMissionOutcome::Succeeded ? TEXT("succeeded") : TEXT("failed"), *Why);

	if (Objectives.IsValidIndex(Current) && World)
	{
		Objectives[Current]->End(GatherContext());
	}
	UOCGameFlowSubsystem* Flow = World ? World->GetSubsystem<UOCGameFlowSubsystem>() : nullptr;
	if (InOutcome == EOCMissionOutcome::Succeeded && ActiveMission)
	{
		if (UOCProgressionSubsystem* Prog = OCMissions::Progression(World))
		{
			if (ActiveMission->CompletesMilestone.IsValid())
			{
				Prog->CompleteMilestone(ActiveMission->CompletesMilestone);
			}
			for (const FGameplayTag& Extra : ActiveMission->ExtraMilestones)
			{
				Prog->CompleteMilestone(Extra);
			}
		}
		if (World && ActiveMission->Reward > 0)
		{
			if (UOCEconomySubsystem* Economy = World->GetGameInstance()->GetSubsystem<UOCEconomySubsystem>())
			{
				Economy->Earn(ActiveMission->Reward, TEXT("mission"));
			}
		}
		if (Flow)
		{
			Flow->ShowBigMessage(LOCTEXT("Passed", "MISSIONE COMPIUTA"),
				ActiveMission->Reward > 0 ? FText::Format(LOCTEXT("Reward", "{0}   +{1} EUR"), ActiveMission->DisplayName, ActiveMission->Reward) : ActiveMission->DisplayName, 4.f);
			Flow->ShowLines(ActiveMission->OutroLines);
		}
	}
	else if (Flow && World && !Flow->IsPlayerDown())
	{
		Flow->ClearLines();
		FString Reason = Why;
		if (!Reason.IsEmpty()) { Reason[0] = FChar::ToUpper(Reason[0]); Reason += TEXT("."); }
		Flow->ShowBigMessage(LOCTEXT("Failed", "MISSIONE FALLITA"), FText::FromString(Reason), 4.f);
	}
	if (Events.IsValid())
	{
		Events->Publish(OCEventTags::MissionEnded(), FVector::ZeroVector, nullptr, InOutcome == EOCMissionOutcome::Succeeded ? 1.f : 0.f);
	}
	OnMissionEnded.Broadcast(ActiveMission, InOutcome);
	if (World)
	{
		// Leave the scene for a moment (bodies, the car you stopped), then clear it.
		FTimerHandle H;
		World->GetTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (!IsMissionActive())
			{
				CleanUpScene();
			}
		}), 8.f, false);
	}
}

void UOCMissionSubsystem::CleanUpScene()
{
	UWorld* World = GetWorld();
	if (UOCCombatSubsystem* Combat = World ? World->GetSubsystem<UOCCombatSubsystem>() : nullptr)
	{
		for (const FName& G : Groups)
		{
			Combat->DespawnGroup(G);
		}
	}
	Groups.Reset();
	CastMembers.Reset();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	for (AOCVehicle* V : MissionVehicles)
	{
		// A mission car the player is driving stays his.
		if (IsValid(V) && (!PC || PC->GetPawn() != V))
		{
			V->Destroy();
		}
	}
	MissionVehicles.Reset();
}

void UOCMissionSubsystem::AbortMission(const TCHAR* Why)
{
	if (IsMissionActive())
	{
		Finish(EOCMissionOutcome::Failed, Why);
	}
}

bool UOCMissionSubsystem::RetryFromCheckpoint()
{
	if (!ActiveMission || Outcome != EOCMissionOutcome::Failed)
	{
		return false;
	}
	CleanUpScene();
	const int32 From = bCheckpointReached ? FMath::Clamp(ActiveMission->CheckpointObjectiveIndex, 0, Objectives.Num() - 1) : 0;
	for (int32 i = From; i < Objectives.Num(); ++i)
	{
		Objectives[i]->Reset();
	}
	// Characters brought in before the checkpoint are needed again.
	const FOCObjectiveContext Ctx = GatherContext();
	for (int32 i = 0; i < From && Ctx.Mission && Ctx.World; ++i)
	{
		for (const FOCMissionCharacter& C : Objectives[i]->Characters)
		{
			SpawnCharacter(C, Objectives[i]->Group, Ctx.PlayerLocation);
		}
	}
	Outcome = EOCMissionOutcome::None;
	UE_LOG(LogOpenCity, Log, TEXT("Mission: retry %s from objective %d"), *ActiveMission->GetName(), From + 1);
	ActivateObjective(From);
	return true;
}

void UOCMissionSubsystem::ForceComplete()
{
	while (IsMissionActive() && Objectives.IsValidIndex(Current))
	{
		Objectives[Current]->Succeed();
		if (Current + 1 >= Objectives.Num())
		{
			Finish(EOCMissionOutcome::Succeeded, TEXT("forced"));
			return;
		}
		ActivateObjective(Current + 1);
	}
}

// ---- Scene helpers for objectives ------------------------------------------------------------

void UOCMissionSubsystem::NoteGroup(FName Group)
{
	Groups.AddUnique(Group);
}

AOCCombatant* UOCMissionSubsystem::SpawnCharacter(const FOCMissionCharacter& C, FName Group, const FVector& NearPlayer)
{
	UWorld* World = GetWorld();
	UOCCombatSubsystem* Combat = World ? World->GetSubsystem<UOCCombatSubsystem>() : nullptr;
	if (!Combat)
	{
		return nullptr;
	}
	const FName CastGroup(*(Group.ToString() + TEXT("_Cast")));
	const FVector At = C.Location.IsNearlyZero() ? NearPlayer + FVector(250.0, 150.0, 0.0) : C.Location;
	AOCCombatant* Actor = Combat->SpawnOne(CastGroup, C.Faction, At, (NearPlayer - At).Rotation(), C.bFemale, C.Name);
	if (Actor)
	{
		Actor->SetFollowPlayer(C.bFollowPlayer);
		NoteGroup(CastGroup);
		CastMembers.Add({ Actor, C.bMustSurvive, C.bFollowPlayer, C.Name });
		UE_LOG(LogOpenCity, Log, TEXT("Mission: %s joins the scene"), *C.Name);
	}
	else
	{
		UE_LOG(LogOpenCity, Warning, TEXT("Mission: no room or no ground for %s at %s"), *C.Name, *At.ToCompactString());
	}
	return Actor;
}

bool UOCMissionSubsystem::AlliesNear(const FVector& Location, float RadiusCm) const
{
	for (const FCast& C : CastMembers)
	{
		if (C.bFollow && C.Actor.IsValid() && !C.Actor->IsDead()
			&& FVector::DistSquared2D(C.Actor->GetActorLocation(), Location) > FMath::Square(RadiusCm))
		{
			return false;
		}
	}
	return true;
}

AOCVehicle* UOCMissionSubsystem::SpawnMissionVehicle(const FString& Name, const FVector& From, const FVector& Toward)
{
	UWorld* World = GetWorld();
	const FString Bp = Name.IsEmpty() ? TEXT("Coupe") : Name;
	UClass* Class = LoadClass<AOCVehicle>(nullptr, *FString::Printf(TEXT("/Game/Vehicles/Blueprints/BP_OCVehicle_%s.BP_OCVehicle_%s_C"), *Bp, *Bp));
	if (!World || !Class)
	{
		return nullptr;
	}
	// On a lane of the road it will drive, facing along it; slide along the lane past anything parked there.
	TArray<FOCRoutePoint> Route;
	if (!UOCAutopilotComponent::BuildRoute(World, From, Toward, Route))
	{
		UE_LOG(LogOpenCity, Warning, TEXT("Mission: no road for a %s from %s"), *Bp, *From.ToCompactString());
		return nullptr;
	}
	FOCRouteFollower Lane;
	Lane.SetRoute(Route, 20.0);
	FVector At = Lane.PointAt(0.0);
	FRotator Facing = Lane.DirectionAt(2.0).Rotation();
	for (double Along = 0.0; Along < FMath::Min(80.0, Lane.GetLength()); Along += 12.0)
	{
		At = Lane.PointAt(Along);
		Facing = Lane.DirectionAt(Along).Rotation();
		TArray<FOverlapResult> Hits;
		FCollisionObjectQueryParams Movers;
		Movers.AddObjectTypesToQuery(ECC_Vehicle);
		Movers.AddObjectTypesToQuery(ECC_Pawn);
		Movers.AddObjectTypesToQuery(ECC_PhysicsBody);
		if (!World->OverlapMultiByObjectType(Hits, At + FVector(0.0, 0.0, 150.0), FQuat::Identity, Movers, FCollisionShape::MakeSphere(450.f)))
		{
			break;
		}
	}
	// Only once the ground there is loaded.
	FHitResult Hit;
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	if (!World->LineTraceSingleByObjectType(Hit, At + FVector(0.0, 0.0, 2000.0), At - FVector(0.0, 0.0, 3000.0), Objects))
	{
		UE_LOG(LogOpenCity, Verbose, TEXT("Mission: no ground loaded yet for a %s at %s"), *Bp, *At.ToCompactString());
		return nullptr;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AOCVehicle* V = World->SpawnActor<AOCVehicle>(Class, Hit.ImpactPoint + FVector(0.0, 0.0, 80.0), FRotator(0.f, Facing.Yaw, 0.f), SP);
	if (V)
	{
		MissionVehicles.Add(V);
		UE_LOG(LogOpenCity, Log, TEXT("Mission: %s on the road at %s"), *V->GetName(), *V->GetActorLocation().ToCompactString());
	}
	return V;
}

FString UOCMissionSubsystem::Describe() const
{
	if (!ActiveMission)
	{
		return FString::Printf(TEXT("none (%d available)"), GetAvailableMissions().Num());
	}
	const TCHAR* OutcomeText = Outcome == EOCMissionOutcome::None ? TEXT("running")
		: Outcome == EOCMissionOutcome::Succeeded ? TEXT("succeeded") : TEXT("failed");
	const UOCObjective* Obj = GetCurrentObjective();
	return FString::Printf(TEXT("%s %s, objective %d/%d (%s, %.0f s, waypoint %s)%s"), *ActiveMission->GetName(), OutcomeText,
		Current + 1, Objectives.Num(), Obj ? *Obj->Description.ToString() : TEXT("-"), Obj ? Obj->ActiveSeconds : 0.f,
		Obj ? *Obj->GetWaypoint().ToCompactString() : TEXT("-"), bCheckpointReached ? TEXT(" [checkpoint]") : TEXT(""));
}

#undef LOCTEXT_NAMESPACE

AOCVehicle* UOCMissionSubsystem::SpawnPlayerVehicle(const FString& Name, const FVector& NearPlayer)
{
	AOCVehicle* V = SpawnMissionVehicle(Name, NearPlayer, NearPlayer + FVector(3000.0, 0.0, 0.0));
	if (V)
	{
		MissionVehicles.Remove(V); // his to keep
	}
	return V;
}
