#include "Combat/OCCombatSubsystem.h"

#include "Combat/OCCombatSettings.h"
#include "Engine/World.h"
#include "Events/OCEventSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "OCLog.h"
#include "Player/OCCharacter.h"
#include "TimerManager.h"
#include "Wanted/OCWantedSubsystem.h"

const FName UOCCombatSubsystem::PoliceGroup(TEXT("Police"));

namespace OCCombatPool
{
	constexpr float UpdateInterval = 0.25f;
	constexpr double DespawnCm = 15000.0;     // officers left behind this far go back to the pool
	constexpr double BodySeconds = 25.0;      // bodies out of the way after this long
}

bool UOCCombatSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UOCCombatSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	const int32 N = GetDefault<UOCCombatSettings>()->PoolSize;
	for (int32 i = 0; i < N; ++i)
	{
		if (AOCCombatant* C = InWorld.SpawnActor<AOCCombatant>(FVector(0.0, 0.0, -30000.0), FRotator::ZeroRotator, Params))
		{
			Pool.Add(C);
		}
	}
	InWorld.GetTimerManager().SetTimer(UpdateTimer, FTimerDelegate::CreateUObject(this, &UOCCombatSubsystem::Update),
		OCCombatPool::UpdateInterval, true);
}

void UOCCombatSubsystem::Deinitialize()
{
	Pool.Reset();
	Super::Deinitialize();
}

AOCCombatant* UOCCombatSubsystem::FreeCombatant() const
{
	for (AOCCombatant* C : Pool)
	{
		if (IsValid(C) && !C->IsActive()) return C;
	}
	return nullptr;
}

bool UOCCombatSubsystem::FindGround(const FVector& Near, FVector& OutFeet) const
{
	FHitResult Hit;
	const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	FCollisionQueryParams Q(SCENE_QUERY_STAT(OCCombatGround), false);
	// From well above, so a spot inside a building lands on its roof rather than nowhere; reject roofs below.
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Near + FVector(0.0, 0.0, 600.0), Near - FVector(0.0, 0.0, 1500.0), Objects, Q)
		&& !Hit.bStartPenetrating && Hit.ImpactPoint.Z < Near.Z + 400.0 && Hit.ImpactNormal.Z > 0.7)
	{
		OutFeet = Hit.ImpactPoint;
		return true;
	}
	return false;
}

AOCCombatant* UOCCombatSubsystem::SpawnOne(FName Group, EOCFaction Faction, const FVector& Where, const FRotator& Facing, bool bFemale, const FString& DisplayName)
{
	AOCCombatant* C = FreeCombatant();
	FVector Feet;
	if (!C || !FindGround(Where, Feet))
	{
		return nullptr;
	}
	C->Activate(Faction, Group, Feet, Facing, bFemale, DisplayName);
	return C;
}

int32 UOCCombatSubsystem::SpawnGroup(FName Group, EOCFaction Faction, const FVector& Center, int32 Count, float RadiusCm, const FString& DisplayName)
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Player = PC ? PC->GetPawn() : nullptr;
	int32 Spawned = 0;
	for (int32 Try = 0; Try < Count * 10 && Spawned < Count; ++Try)
	{
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const float R = Try < Count ? RadiusCm * FMath::Sqrt(FMath::FRand()) : RadiusCm * 0.3f * FMath::FRand();
		const FVector At = Center + FVector(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, 0.0);
		// Never right on top of the player: give him a moment to see them coming.
		if (Player && FVector::DistSquared2D(At, Player->GetActorLocation()) < FMath::Square(1500.0))
		{
			continue;
		}
		const FRotator Facing = (Center - At).Rotation();
		if (SpawnOne(Group, Faction, At, Facing, FMath::FRand() < 0.25f, DisplayName))
		{
			++Spawned;
		}
	}
	UE_CLOG(Spawned > 0, LogOpenCity, Log, TEXT("Combat: group %s: %d of %d at %s"), *Group.ToString(), Spawned, Count, *Center.ToCompactString());
	return Spawned;
}

int32 UOCCombatSubsystem::CountAlive(FName Group) const
{
	int32 N = 0;
	for (const AOCCombatant* C : Pool)
	{
		N += (IsValid(C) && C->IsActive() && !C->IsDead() && C->GetGroup() == Group) ? 1 : 0;
	}
	return N;
}

int32 UOCCombatSubsystem::CountActive(FName Group) const
{
	int32 N = 0;
	for (const AOCCombatant* C : Pool)
	{
		N += (IsValid(C) && C->IsActive() && C->GetGroup() == Group) ? 1 : 0;
	}
	return N;
}

void UOCCombatSubsystem::DespawnGroup(FName Group)
{
	for (AOCCombatant* C : Pool)
	{
		if (IsValid(C) && C->IsActive() && C->GetGroup() == Group)
		{
			C->Deactivate();
		}
	}
}

void UOCCombatSubsystem::DespawnAll()
{
	for (AOCCombatant* C : Pool)
	{
		if (IsValid(C) && C->IsActive()) C->Deactivate();
	}
}

void UOCCombatSubsystem::StandDownPolice()
{
	DespawnGroup(PoliceGroup);
	PoliceCooldownUntil = GetWorld()->GetTimeSeconds() + 5.0;
	bBustedSent = false;
}

FString UOCCombatSubsystem::DescribeStats() const
{
	int32 Active = 0, Dead = 0, Police = 0, Seeing = 0;
	for (const AOCCombatant* C : Pool)
	{
		if (!IsValid(C) || !C->IsActive()) continue;
		++Active;
		Dead += C->IsDead() ? 1 : 0;
		Police += C->GetGroup() == PoliceGroup ? 1 : 0;
		Seeing += (!C->IsDead() && C->CanSeePlayer()) ? 1 : 0;
	}
	return FString::Printf(TEXT("combat: %d active (%d police, %d dead, %d see the player), pool %d"), Active, Police, Dead, Seeing, Pool.Num());
}

void UOCCombatSubsystem::Update()
{
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	const double Now = World ? World->GetTimeSeconds() : 0.0;

	// Old bodies go back to the pool.
	for (AOCCombatant* C : Pool)
	{
		if (IsValid(C) && C->IsActive() && C->IsDead() && Now - C->GetDeathTime() > OCCombatPool::BodySeconds)
		{
			C->Deactivate();
		}
	}
	if (Player)
	{
		UpdatePolice(Player);
	}
}

void UOCCombatSubsystem::UpdatePolice(APawn* Player)
{
	UWorld* World = GetWorld();
	UOCWantedSubsystem* Wanted = World->GetSubsystem<UOCWantedSubsystem>();
	const UOCCombatSettings* S = GetDefault<UOCCombatSettings>();
	const int32 Level = Wanted ? (int32)Wanted->GetHeatLevel() : 0;
	const double Now = World->GetTimeSeconds();
	const FVector PlayerAt = Player->GetActorLocation();
	const bool bPlayerDown = Cast<IOCDamageable>(Player) && Cast<IOCDamageable>(Player)->IsDead();

	// Sightings, arrests, stragglers.
	float BestArrest = 0.f;
	for (AOCCombatant* C : Pool)
	{
		if (!IsValid(C) || !C->IsActive() || C->GetGroup() != PoliceGroup || C->IsDead()) continue;
		if (C->CanSeePlayer() && Wanted)
		{
			Wanted->ReportSighting(PlayerAt);
		}
		BestArrest = FMath::Max(BestArrest, C->GetArrestProgress());
		const bool bFar = FVector::Dist(C->GetActorLocation(), PlayerAt) > OCCombatPool::DespawnCm;
		if (bFar || (Level == 0 && !C->CanSeePlayer()))
		{
			C->Deactivate();
		}
	}
	if (BestArrest >= S->ArrestSeconds && !bBustedSent && !bPlayerDown)
	{
		bBustedSent = true;
		UE_LOG(LogOpenCity, Log, TEXT("Combat: the player is arrested"));
		if (AOCCharacter* Char = Cast<AOCCharacter>(Player))
		{
			Char->GoDown(/*bPlayDeath*/ false);
		}
		if (UOCEventSubsystem* Events = World->GetSubsystem<UOCEventSubsystem>())
		{
			Events->Publish(OCEventTags::PlayerBusted(), PlayerAt, nullptr, 1.f);
		}
		return;
	}

	// Dispatch: top up to the officers this level calls for, out of the player's view.
	if (Level <= 0 || bPlayerDown || Now < PoliceCooldownUntil || S->OfficersPerLevel.IsEmpty())
	{
		return;
	}
	const int32 Want = S->OfficersPerLevel[FMath::Clamp(Level - 1, 0, S->OfficersPerLevel.Num() - 1)];
	const int32 Have = CountAlive(PoliceGroup);
	if (Have >= Want)
	{
		return;
	}
	const APlayerController* PC = World->GetFirstPlayerController();
	const FVector ViewDir = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D() : FVector::ForwardVector;
	// One per update: officers arrive over a few seconds, not all at once.
	for (int32 Try = 0; Try < 8; ++Try)
	{
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
		if (FVector::DotProduct(Dir, ViewDir) > 0.3f) continue; // behind or beside the camera
		const float Dist = FMath::FRandRange(S->PoliceSpawnMinM, S->PoliceSpawnMaxM) * 100.f;
		if (SpawnOne(PoliceGroup, EOCFaction::Police, PlayerAt + Dir * Dist, (-Dir).Rotation(), FMath::FRand() < 0.3f, TEXT("Polizia")))
		{
			UE_LOG(LogOpenCity, Log, TEXT("Combat: officer dispatched (%d/%d, wanted %d)"), Have + 1, Want, Level);
			break;
		}
	}
}
