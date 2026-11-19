#include "Player/OCCharacterAnimInstance.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Player/OCCharacter.h"
#include "GameFramework/Character.h"
#include "Player/OCAnimStateSource.h"

void UOCCharacterAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	Character = Cast<ACharacter>(TryGetPawnOwner());
	Movement = Character.IsValid() ? Character->GetCharacterMovement() : nullptr;
}

void UOCCharacterAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	const ACharacter* C = Character.Get();
	const UCharacterMovementComponent* M = Movement.Get();
	if (!C || !M)
	{
		return;
	}

	const FVector Velocity = M->Velocity;
	OCSpeed = Velocity.Size2D();
	bOCHasAcceleration = !M->GetCurrentAcceleration().IsNearlyZero();
	bOCInAir = M->IsFalling();
	bOCCrouched = M->IsCrouching();
	// The player drives aim and gait through its own state; other characters (NPCs) through IOCAnimStateSource.
	if (const AOCCharacter* Player = Cast<AOCCharacter>(C))
	{
		bOCAiming = Player->IsAiming();
		bOCSprinting = Player->IsSprinting();
		OCGait = Player->GetGait();
	}
	else
	{
		const IOCAnimStateSource* Src = Cast<IOCAnimStateSource>(C);
		bOCAiming = Src && Src->IsAimingForAnim();
		bOCSprinting = OCSpeed > 450.f;
		OCGait = bOCAiming ? EOCGait::Aim : (OCSpeed > 450.f ? EOCGait::Sprint : EOCGait::Jog);
	}

	const FRotator Facing = C->GetActorRotation();
	OCDirection = OCSpeed > 1.f ? FRotator::NormalizeAxis(Velocity.Rotation().Yaw - Facing.Yaw) : 0.f;

	const FRotator Delta = (C->GetBaseAimRotation() - Facing).GetNormalized();
	OCAimPitch = FMath::Clamp(Delta.Pitch, -90.f, 90.f);
}
