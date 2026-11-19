#include "Combat/OCHealthComponent.h"

#include "Combat/OCCombatSettings.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace OCHealthTick
{
	constexpr float Interval = 0.25f;
}

UOCHealthComponent::UOCHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false; // regen on a timer
}

void UOCHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	ResetHealth();
	GetWorld()->GetTimerManager().SetTimer(RegenTimer, this, &UOCHealthComponent::RegenTick, OCHealthTick::Interval, true);
}

void UOCHealthComponent::ResetHealth()
{
	Health.Reset(GetDefault<UOCCombatSettings>()->PlayerHealth);
	OnHealthChanged.Broadcast(Health.Fraction(), 0.f);
}

bool UOCHealthComponent::TakeDamage(float Amount, const AActor* Instigator)
{
	const UWorld* W = GetWorld();
	const float Lost = Health.Apply(Amount, W ? W->GetTimeSeconds() : 0.0);
	if (Lost <= 0.f)
	{
		return false;
	}
	OnHealthChanged.Broadcast(Health.Fraction(), Lost);
	if (Health.IsDead())
	{
		OnDied.Broadcast(Instigator);
	}
	return true;
}

void UOCHealthComponent::Heal(float Amount)
{
	Health.Heal(Amount);
	OnHealthChanged.Broadcast(Health.Fraction(), 0.f);
}

void UOCHealthComponent::RegenTick()
{
	const UOCCombatSettings* S = GetDefault<UOCCombatSettings>();
	const float Before = Health.Current;
	Health.Regen(OCHealthTick::Interval, GetWorld()->GetTimeSeconds(), S->RegenDelaySeconds, S->RegenPerSecond, S->RegenCap);
	if (Health.Current != Before)
	{
		OnHealthChanged.Broadcast(Health.Fraction(), 0.f);
	}
}
