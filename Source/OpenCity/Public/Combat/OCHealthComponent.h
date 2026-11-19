#pragma once

#include "CoreMinimal.h"
#include "Combat/OCHealth.h"
#include "Components/ActorComponent.h"
#include "OCHealthComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FOCOnHealthChanged, float /*Fraction*/, float /*Lost*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FOCOnDied, const AActor* /*Killer*/);

/** Hit points with delayed regeneration (FOCHealth), for the player. Regen runs on a 4 Hz timer, not Tick. */
UCLASS(ClassGroup = (OpenCity), meta = (BlueprintSpawnableComponent))
class OPENCITY_API UOCHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOCHealthComponent();

	/** Take damage; returns whether anything was lost. Broadcasts OnDied at zero. */
	bool TakeDamage(float Amount, const AActor* Instigator);
	void ResetHealth();
	void Heal(float Amount);

	float GetFraction() const { return Health.Fraction(); }
	float GetCurrent() const { return Health.Current; }
	bool IsDead() const { return Health.IsDead(); }

	FOCOnHealthChanged OnHealthChanged;
	FOCOnDied OnDied;

protected:
	virtual void BeginPlay() override;

private:
	void RegenTick();

	FOCHealth Health;
	FTimerHandle RegenTimer;
};
