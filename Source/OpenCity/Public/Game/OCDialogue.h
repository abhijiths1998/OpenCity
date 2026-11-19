#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "OCDialogue.generated.h"

/** One line of subtitled dialogue (missions: intros, objectives, outros). */
USTRUCT(BlueprintType)
struct OPENCITY_API FOCDialogueLine
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	FText Speaker;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	FText Text;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue", meta = (ClampMin = "0.5", Units = "s"))
	float Seconds = 4.f;

	/** Only shown when this story milestone is complete (e.g. the ending chosen); empty = always. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dialogue")
	FGameplayTag OnlyIf;
};
