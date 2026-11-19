#include "Combat/OCCombatant.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Combat/OCCombatSettings.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Events/OCEventSubsystem.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OCLog.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Vehicles/OCDrivable.h"
#include "Wanted/OCWantedSubsystem.h"

namespace OCCombatant
{
	constexpr float ThinkInterval = 0.2f;
	const FVector PoolLocation(0.0, 0.0, -30000.0);

	FLinearColor VestColor(EOCFaction F)
	{
		switch (F)
		{
		case EOCFaction::Police: return FLinearColor(0.03f, 0.06f, 0.25f);  // navy
		case EOCFaction::Ally:   return FLinearColor(0.55f, 0.45f, 0.25f);  // sand
		case EOCFaction::Civilian: return FLinearColor(0.3f, 0.3f, 0.3f);  // grey
		default:                 return FLinearColor(0.35f, 0.04f, 0.04f);  // oxblood
		}
	}
}

AOCCombatant::AOCCombatant()
{
	PrimaryActorTick.bCanEverTick = true;     // movement input each frame while active (see class comment)
	PrimaryActorTick.bStartWithTickEnabled = false;
	AutoPossessAI = EAutoPossessAI::Disabled;
	bUseControllerRotationYaw = false;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 90.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -90.f), FRotator(0.f, -90.f, 0.f));
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bRunPhysicsWithNoController = true;  // no AI controller: the brain drives movement input directly
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 540.f, 0.f);
	Move->MaxWalkSpeed = 420.f;

	Vest = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Vest"));
	Vest->SetupAttachment(GetMesh());
	Vest->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Vest->SetCastShadow(false);
	Vest->SetRelativeLocation(FVector(0.f, 0.f, 128.f));       // chest height on the mannequin
	Vest->SetRelativeScale3D(FVector(0.42f, 0.28f, 0.42f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
	if (Cube.Succeeded())
	{
		Vest->SetStaticMesh(Cube.Object);
	}
}

void AOCCombatant::BeginPlay()
{
	Super::BeginPlay();
	VestMaterial = Vest->CreateDynamicMaterialInstance(0);
	Deactivate();
}

void AOCCombatant::Activate(EOCFaction InFaction, FName InGroup, const FVector& FeetLocation, const FRotator& Facing, bool bFemale, const FString& InDisplayName)
{
	const UOCCombatSettings* S = GetDefault<UOCCombatSettings>();
	Faction = InFaction;
	Group = InGroup;
	DisplayName = InDisplayName;
	MaxHealth = Health = S->CombatantHealth * (InFaction == EOCFaction::Ally ? 3.f : 1.f);
	bDead = false;
	bActive = true;
	bAiming = false;
	bSeesPlayer = false;
	bFollowPlayer = false;
	ArrestProgress = 0.f;
	AimingSince = -1.0;
	Brain = FOCCombatBrain();
	Params.EngageRangeCm = S->EngageRangeM * 100.0;
	Params.FireIntervalSeconds = S->CombatantFireInterval * FMath::FRandRange(0.85f, 1.25f); // not all in step
	Home = FeetLocation;

	if (USkeletalMesh* Mesh = (bFemale ? S->FemaleMesh : S->MaleMesh).LoadSynchronous())
	{
		GetMesh()->SetSkeletalMeshAsset(Mesh);
	}
	if (UClass* Anim = S->AnimClass.LoadSynchronous())
	{
		GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
		GetMesh()->SetAnimInstanceClass(Anim);
	}
	if (VestMaterial)
	{
		VestMaterial->SetVectorParameterValue(TEXT("Color"), OCCombatant::VestColor(InFaction));
	}
	GetCharacterMovement()->MaxWalkSpeed = S->CombatantRunSpeed;

	SetActorLocationAndRotation(FeetLocation + FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0),
		FRotator(0.f, Facing.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	SetActorTickEnabled(true);
	GetWorldTimerManager().SetTimer(ThinkTimer, this, &AOCCombatant::Think, OCCombatant::ThinkInterval, true,
		FMath::FRandRange(0.f, OCCombatant::ThinkInterval));
}

void AOCCombatant::Deactivate()
{
	bActive = false;
	bAiming = false;
	MoveScale = 0.f;
	GetWorldTimerManager().ClearTimer(ThinkTimer);
	SetActorTickEnabled(false);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetActorLocation(OCCombatant::PoolLocation, false, nullptr, ETeleportType::TeleportPhysics);
}

void AOCCombatant::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bActive || bDead)
	{
		return;
	}
	if (MoveScale > 0.f)
	{
		AddMovementInput(MoveDir, MoveScale);
	}
}

void AOCCombatant::Think()
{
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Target = PC ? PC->GetPawn() : nullptr;
	if (!bActive || bDead || !Target)
	{
		MoveScale = 0.f;
		return;
	}

	const FVector Eye = GetActorLocation() + FVector(0.0, 0.0, 60.0);
	const FVector Aim = Target->GetActorLocation() + FVector(0.0, 0.0, 30.0);
	const double Dist = FVector::Dist(GetActorLocation(), Target->GetActorLocation());

	// Line of sight against the world only (other people don't block a shot here).
	FHitResult Block;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(OCCombatantSight), false, this);
	Q.AddIgnoredActor(Target);
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	bSeesPlayer = Dist < Params.EngageRangeCm * 1.5 && !World->LineTraceSingleByObjectType(Block, Eye, Aim, Objects, Q);

	const UOCWantedSubsystem* Wanted = World->GetSubsystem<UOCWantedSubsystem>();
	const int32 Heat = Wanted ? (int32)Wanted->GetHeatLevel() : 0;
	const bool bTargetDown = Cast<IOCDamageable>(Target) && Cast<IOCDamageable>(Target)->IsDead();

	FOCCombatPerception P;
	P.DistanceCm = Dist;
	P.bLineOfSight = bSeesPlayer;
	P.Now = World->GetTimeSeconds();
	P.bHostile = !bTargetDown && (Faction == EOCFaction::Gang || (Faction == EOCFaction::Police && Heat >= 2));
	// Only arrest someone on foot; a driver at wanted level 1 is just followed.
	P.bArrestOnly = !bTargetDown && Faction == EOCFaction::Police && Heat == 1 && !Cast<IOCDrivable>(Target);

	bool bFire = false;
	EOCCombatAction Action = Brain.Decide(P, Params, bFire);
	if (Faction == EOCFaction::Gang && !bSeesPlayer && Dist > Params.EngageRangeCm * 1.5 && Brain.FirstSeen < 0.0)
	{
		Action = EOCCombatAction::Idle; // waits at its post until the player comes
	}
	if (Faction == EOCFaction::Ally || Faction == EOCFaction::Civilian)
	{
		Action = bFollowPlayer && Dist > 500.0 ? EOCCombatAction::Approach : EOCCombatAction::Idle;
	}

	const FVector To = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	bAiming = Action == EOCCombatAction::Hold || Action == EOCCombatAction::Retreat || bFire;
	GetCharacterMovement()->bOrientRotationToMovement = !bAiming;
	switch (Action)
	{
	case EOCCombatAction::Approach: MoveDir = To; MoveScale = 1.f; break;
	case EOCCombatAction::Retreat:  MoveDir = -To; MoveScale = 0.6f; break;
	case EOCCombatAction::Arrest:   MoveDir = To; MoveScale = 0.2f; break;
	default:                        MoveScale = 0.f; break;
	}
	if (bAiming && !To.IsNearlyZero())
	{
		SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
	}
	if (bAiming && AimingSince < 0.0)
	{
		AimingSince = P.Now;
	}
	else if (!bAiming)
	{
		AimingSince = -1.0;
	}

	ArrestProgress = Action == EOCCombatAction::Arrest ? ArrestProgress + OCCombatant::ThinkInterval : 0.f;

	if (bFire)
	{
		Shoot(Target, Dist);
	}
}

void AOCCombatant::Shoot(APawn* Target, double Distance)
{
	UWorld* World = GetWorld();
	const UOCCombatSettings* S = GetDefault<UOCCombatSettings>();
	const double Aimed = AimingSince >= 0.0 ? World->GetTimeSeconds() - AimingSince : 0.0;
	const bool bHit = FMath::FRand() < FOCCombatBrain::HitChance(Distance, Target->GetVelocity().Size(), Aimed);
	if (bHit)
	{
		if (IOCDamageable* D = Cast<IOCDamageable>(Target))
		{
			D->ApplyDamage(S->CombatantDamage, FVector::ZeroVector, this);
		}
		// Shots through a car's windows reach the driver too, at a fraction.
		if (const IOCDrivable* Car = Cast<IOCDrivable>(Target))
		{
			if (IOCDamageable* Driver = Cast<IOCDamageable>(Car->GetDriverPawn()))
			{
				Driver->ApplyDamage(S->CombatantDamage * 0.35f, FVector::ZeroVector, this);
			}
		}
	}
	if (UOCEventSubsystem* Events = World->GetSubsystem<UOCEventSubsystem>())
	{
		Events->Publish(OCEventTags::Gunshot(), GetActorLocation(), this, 0.5f); // peds run; not the player's crime
	}
	UE_LOG(LogOpenCity, Verbose, TEXT("%s shoots %s: %s"), *GetName(), *Target->GetName(), bHit ? TEXT("hit") : TEXT("miss"));
}

bool AOCCombatant::ApplyDamage(float Amount, const FVector& Impulse, const AActor* Instigator)
{
	if (!bActive || bDead || Amount <= 0.f)
	{
		return false;
	}
	Health -= Amount;
	// Being shot reveals the shooter: react at once.
	Brain.FirstSeen = Brain.FirstSeen < 0.0 ? GetWorld()->GetTimeSeconds() - Params.ReactionSeconds : Brain.FirstSeen;
	if (Health <= 0.f)
	{
		Die(Instigator);
	}
	return true;
}

void AOCCombatant::Die(const AActor* Killer)
{
	bDead = true;
	bAiming = false;
	MoveScale = 0.f;
	DeathTime = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().ClearTimer(ThinkTimer);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	const TArray<TSoftObjectPtr<UAnimSequence>>& Anims = GetDefault<UOCCombatSettings>()->DeathAnims;
	if (!Anims.IsEmpty())
	{
		if (UAnimSequence* Anim = Anims[FMath::RandRange(0, Anims.Num() - 1)].LoadSynchronous())
		{
			GetMesh()->PlayAnimation(Anim, false);
		}
	}
	UE_LOG(LogOpenCity, Log, TEXT("Combat: %s (%s, %s) killed by %s"), *GetName(), *DisplayName, *Group.ToString(), *GetNameSafe(Killer));
	if (UOCEventSubsystem* Events = GetWorld()->GetSubsystem<UOCEventSubsystem>())
	{
		// Killing an officer is the worst crime there is; a gangster counts as a killing too.
		Events->Publish(OCEventTags::Murder(), GetActorLocation(), Killer, Faction == EOCFaction::Police ? 1.5f : 1.f);
	}
}
