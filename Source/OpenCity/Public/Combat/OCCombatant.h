#pragma once

#include "CoreMinimal.h"
#include "Combat/OCCombatBrain.h"
#include "GameFramework/Character.h"
#include "Damage/OCDamageable.h"
#include "Player/OCAnimStateSource.h"
#include "OCCombatant.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/** Whose side a combatant is on. */
UENUM(BlueprintType)
enum class EOCFaction : uint8
{
	Gang,     // Salvi's and Rocco's men: shoot the player on sight
	Police,   // react to the wanted level: arrest at 1, shoot from 2
	Ally,     // story characters with the player: never shoot him
	Civilian, // story characters who don't fight (Dario at the end, Salvi cornered)
};

/**
 * An armed NPC on foot (M6/M7): mission enemies, police officers, story characters. Pooled by
 * UOCCombatSubsystem. Mannequin mesh with the shared anim blueprint, plus a coloured vest so the
 * factions read apart. Decisions come from FOCCombatBrain at 5 Hz; Tick only feeds the decided
 * movement into the character movement component each frame (it needs input every frame) and is
 * enabled only while the combatant is active.
 */
UCLASS(NotBlueprintable)
class OPENCITY_API AOCCombatant : public ACharacter, public IOCDamageable, public IOCAnimStateSource
{
	GENERATED_BODY()

public:
	AOCCombatant();

	/** Out of the pool: at Where, on Faction's side, belonging to Group (a mission objective, "Police"). */
	void Activate(EOCFaction InFaction, FName InGroup, const FVector& FeetLocation, const FRotator& Facing, bool bFemale, const FString& InDisplayName);
	/** Back into the pool. */
	void Deactivate();
	bool IsActive() const { return bActive; }

	EOCFaction GetFaction() const { return Faction; }
	FName GetGroup() const { return Group; }
	const FString& GetDisplayName() const { return DisplayName; }
	double GetDeathTime() const { return DeathTime; }
	/** Seconds this officer has been close enough to arrest the player (reset when not). */
	float GetArrestProgress() const { return ArrestProgress; }
	bool CanSeePlayer() const { return bSeesPlayer; }

	/** Mission allies follow the player; enemies hold a spot until they see the player. */
	void SetFollowPlayer(bool bFollow) { bFollowPlayer = bFollow; }

	// IOCDamageable
	virtual bool ApplyDamage(float Amount, const FVector& Impulse, const AActor* Instigator) override;
	virtual float GetHealthFraction() const override { return Health / FMath::Max(MaxHealth, 1.f); }
	virtual bool IsDead() const override { return bDead; }

	// IOCAnimStateSource
	virtual bool IsAimingForAnim() const override { return bAiming; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	void Think();
	void Shoot(APawn* Target, double Distance);
	void Die(const AActor* Killer);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Vest;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> VestMaterial;

	FOCCombatBrain Brain;
	FOCCombatBrainParams Params;
	EOCFaction Faction = EOCFaction::Gang;
	FName Group;
	FString DisplayName;
	float Health = 80.f;
	float MaxHealth = 80.f;
	bool bActive = false;
	bool bDead = false;
	bool bAiming = false;
	bool bSeesPlayer = false;
	bool bFollowPlayer = false;
	double DeathTime = 0.0;
	double AimingSince = -1.0;
	float ArrestProgress = 0.f;
	FVector MoveDir = FVector::ZeroVector;
	float MoveScale = 0.f;
	FVector Home = FVector::ZeroVector;
	FTimerHandle ThinkTimer;
};
