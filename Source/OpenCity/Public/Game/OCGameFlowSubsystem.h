#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Game/OCDialogue.h"
#include "OCGameFlowSubsystem.generated.h"

struct FOCEvent;

/** A big centred message for the HUD (mission passed, wasted, busted, chapter titles). */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOCOnBigMessage, const FText& /*Title*/, const FText& /*Subtitle*/, float /*Seconds*/);
/** One subtitle line for the HUD. */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOCOnSubtitle, const FText& /*Speaker*/, const FText& /*Text*/, float /*Seconds*/);

/**
 * The game's flow outside missions (M6/M7/M9): when the player is wasted or busted the active
 * mission fails, and after RespawnDelaySeconds he wakes at Ospedale San Martino (wasted) or the
 * police HQ (busted) on the nearest open road, with the police stood down, heat cleared and a
 * cut of his money gone. Also the one place the HUD hears big messages from.
 */
UCLASS()
class OPENCITY_API UOCGameFlowSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Show a big message (any feature may call this). */
	void ShowBigMessage(const FText& Title, const FText& Subtitle, float Seconds = 4.f);

	/** Queue lines as subtitles, one after another (lines whose OnlyIf milestone is missing are skipped). */
	void ShowLines(const TArray<FOCDialogueLine>& Lines);
	void ClearLines();

	bool IsPlayerDown() const { return bDown; }
	int32 GetTimesWasted() const { return TimesWasted; }
	int32 GetTimesBusted() const { return TimesBusted; }

	FOCOnBigMessage OnBigMessage;
	FOCOnSubtitle OnSubtitle;

private:
	void HandleDown(bool bBusted, const FOCEvent& Ev);
	void Respawn();
	void NextLine();

	TArray<FOCDialogueLine> LineQueue;
	FTimerHandle LineTimer;

	bool bDown = false;
	bool bBustedDown = false;
	int32 TimesWasted = 0;
	int32 TimesBusted = 0;
	FTimerHandle RespawnTimer;
};
