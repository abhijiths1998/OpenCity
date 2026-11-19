#include "Game/OCGameFlowSubsystem.h"

#include "Combat/OCCombatSettings.h"
#include "Combat/OCCombatSubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Events/OCEventSubsystem.h"
#include "Game/OCEconomySubsystem.h"
#include "GameFramework/PlayerController.h"
#include "Missions/OCMissionSubsystem.h"
#include "OCLog.h"
#include "Player/OCCharacter.h"
#include "Progression/OCProgressionSubsystem.h"
#include "TimerManager.h"
#include "Vehicles/OCDrivable.h"
#include "Wanted/OCWantedSubsystem.h"
#include "World/OCRoadGraph.h"

#define LOCTEXT_NAMESPACE "OCGameFlow"

bool UOCGameFlowSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UOCGameFlowSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (UOCEventSubsystem* Events = InWorld.GetSubsystem<UOCEventSubsystem>())
	{
		Events->Subscribe(OCEventTags::PlayerWasted(), this, [this](const FOCEvent& Ev) { HandleDown(false, Ev); });
		Events->Subscribe(OCEventTags::PlayerBusted(), this, [this](const FOCEvent& Ev) { HandleDown(true, Ev); });
	}
}

void UOCGameFlowSubsystem::Deinitialize()
{
	if (UWorld* W = GetWorld())
	{
		if (UOCEventSubsystem* Events = W->GetSubsystem<UOCEventSubsystem>())
		{
			Events->Unsubscribe(this);
		}
	}
	Super::Deinitialize();
}

void UOCGameFlowSubsystem::ShowBigMessage(const FText& Title, const FText& Subtitle, float Seconds)
{
	UE_LOG(LogOpenCity, Log, TEXT("Message: %s / %s"), *Title.ToString(), *Subtitle.ToString());
	OnBigMessage.Broadcast(Title, Subtitle, Seconds);
}

void UOCGameFlowSubsystem::HandleDown(bool bBusted, const FOCEvent& Ev)
{
	if (bDown)
	{
		return;
	}
	bDown = true;
	bBustedDown = bBusted;
	(bBusted ? TimesBusted : TimesWasted)++;
	UWorld* World = GetWorld();
	if (UOCMissionSubsystem* Missions = World->GetSubsystem<UOCMissionSubsystem>())
	{
		Missions->AbortMission(bBusted ? TEXT("busted") : TEXT("wasted"));
	}
	ShowBigMessage(bBusted ? LOCTEXT("Busted", "ARRESTATO") : LOCTEXT("Wasted", "A TERRA"),
		bBusted ? LOCTEXT("BustedSub", "The questura keeps your gun and some of your cash.")
			: LOCTEXT("WastedSub", "San Martino will patch you up. It isn't free."),
		GetDefault<UOCCombatSettings>()->RespawnDelaySeconds);
	World->GetTimerManager().SetTimer(RespawnTimer, FTimerDelegate::CreateUObject(this, &UOCGameFlowSubsystem::Respawn),
		FMath::Max(0.1f, GetDefault<UOCCombatSettings>()->RespawnDelaySeconds), false);
}

void UOCGameFlowSubsystem::Respawn()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC)
	{
		bDown = false;
		return;
	}
	const UOCCombatSettings* S = GetDefault<UOCCombatSettings>();
	const FVector2D Layout = bBustedDown ? S->PoliceStationLayoutM : S->HospitalLayoutM;
	FVector Where = FOCRoadGraph::LayoutToWorld(Layout.X, Layout.Y, 0.0);
	FRotator Facing = FRotator::ZeroRotator;
	if (const UOCProgressionSubsystem* Prog = World->GetGameInstance()->GetSubsystem<UOCProgressionSubsystem>())
	{
		Prog->FindOpenRoadNear(Where, Where, Facing);
	}

	// Out of the car first if he went down at the wheel.
	if (IOCDrivable* Car = Cast<IOCDrivable>(PC->GetPawn()))
	{
		Car->EjectDriverTo(Where + FVector(0.0, 0.0, 120.0));
	}
	if (AOCCharacter* Char = Cast<AOCCharacter>(PC->GetPawn()))
	{
		Char->Revive(Where + FVector(0.0, 0.0, 100.0), Facing);
		if (bBustedDown && Char->GetWeapon())
		{
			Char->GetWeapon()->AddAmmo(-1000); // the questura keeps the spare rounds
		}
	}
	if (UOCWantedSubsystem* Wanted = World->GetSubsystem<UOCWantedSubsystem>())
	{
		Wanted->ClearHeat();
	}
	if (UOCCombatSubsystem* Combat = World->GetSubsystem<UOCCombatSubsystem>())
	{
		Combat->StandDownPolice();
	}
	if (UOCEconomySubsystem* Economy = World->GetGameInstance()->GetSubsystem<UOCEconomySubsystem>())
	{
		const int32 Fee = FMath::RoundToInt32(Economy->GetMoney() * S->DownPenaltyFraction);
		Economy->Spend(Fee, bBustedDown ? TEXT("fine") : TEXT("hospital"));
	}
	UE_LOG(LogOpenCity, Log, TEXT("GameFlow: respawned at %s (%s)"), *Where.ToCompactString(), bBustedDown ? TEXT("police HQ") : TEXT("hospital"));
	bDown = false;
}

#undef LOCTEXT_NAMESPACE

void UOCGameFlowSubsystem::ShowLines(const TArray<FOCDialogueLine>& Lines)
{
	const UOCProgressionSubsystem* Prog = GetWorld()->GetGameInstance()->GetSubsystem<UOCProgressionSubsystem>();
	const bool bIdle = LineQueue.IsEmpty();
	for (const FOCDialogueLine& L : Lines)
	{
		if (L.OnlyIf.IsValid() && !(Prog && Prog->IsMilestoneComplete(L.OnlyIf)))
		{
			continue;
		}
		LineQueue.Add(L);
	}
	if (bIdle && !LineQueue.IsEmpty())
	{
		NextLine();
	}
}

void UOCGameFlowSubsystem::ClearLines()
{
	LineQueue.Reset();
	GetWorld()->GetTimerManager().ClearTimer(LineTimer);
}

void UOCGameFlowSubsystem::NextLine()
{
	if (LineQueue.IsEmpty())
	{
		return;
	}
	const FOCDialogueLine L = LineQueue[0];
	UE_LOG(LogOpenCity, Log, TEXT("Line: %s: %s"), *L.Speaker.ToString(), *L.Text.ToString());
	OnSubtitle.Broadcast(L.Speaker, L.Text, L.Seconds);
	GetWorld()->GetTimerManager().SetTimer(LineTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (!LineQueue.IsEmpty())
		{
			LineQueue.RemoveAt(0);
		}
		NextLine();
	}), FMath::Max(0.5f, L.Seconds), false);
}
