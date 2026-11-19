#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OCMissionMarker.generated.h"

class UStaticMeshComponent;
class UOCMissionData;

/** Where a mission starts: a gold ring on the ground with a beacon. Placed and hidden by UOCMissionSubsystem; no Tick. */
UCLASS(NotBlueprintable)
class OPENCITY_API AOCMissionMarker : public AActor
{
	GENERATED_BODY()

public:
	AOCMissionMarker();

	void Show(const UOCMissionData* InMission, const FVector& Ground, float RadiusCm, const FLinearColor& Colour = FLinearColor(1.0f, 0.62f, 0.08f));
	void Hide();
	const UOCMissionData* GetMission() const { return Mission.Get(); }
	bool IsShown() const { return bShown; }

	/** Set when the player leaves the ring after a failure, so standing in it doesn't restart at once. */
	bool bArmed = true;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Ring;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Beacon;

	TWeakObjectPtr<const UOCMissionData> Mission;
	bool bShown = false;
};
