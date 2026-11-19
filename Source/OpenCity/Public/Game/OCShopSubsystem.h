#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "OCShopSubsystem.generated.h"

class AOCMissionMarker;

/**
 * Beppe's garage (M10): drive into the officina ring to repair and respray your car, walk into the
 * munizioni ring to buy pistol rounds. Prices and places in UOCShopSettings (Config/DefaultGame.ini).
 * Rings reuse the mission marker look; a purchase needs leaving the ring before the next one.
 */
UCLASS()
class OPENCITY_API UOCShopSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	/** Shop places for the map (world cm). */
	TArray<FVector> GetShopLocations() const;

private:
	void Update();
	void Respray();
	void SellAmmo();

	UPROPERTY(Transient)
	TObjectPtr<AOCMissionMarker> GarageRing;

	UPROPERTY(Transient)
	TObjectPtr<AOCMissionMarker> AmmoRing;

	FTimerHandle Timer;
	bool bInGarage = false;
	bool bInAmmo = false;
};

/** Project Settings > Game > OpenCity Shops. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "OpenCity Shops"))
class OPENCITY_API UOCShopSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Beppe's officina and the ammo counter beside it (layout metres: x east, y north, street height). */
	UPROPERTY(Config, EditAnywhere, Category = "Garage")
	FVector GarageLayoutM = FVector(2199.0, 1164.5, 11.45);  // the street along the yard, east of the gate

	UPROPERTY(Config, EditAnywhere, Category = "Garage")
	FVector AmmoLayoutM = FVector(2137.0, 1100.0, 11.6);     // the side street, south of the gate

	UPROPERTY(Config, EditAnywhere, Category = "Garage", meta = (ClampMin = "0"))
	int32 ResprayPrice = 400;

	UPROPERTY(Config, EditAnywhere, Category = "Garage", meta = (ClampMin = "0"))
	int32 AmmoPrice = 150;

	UPROPERTY(Config, EditAnywhere, Category = "Garage", meta = (ClampMin = "1"))
	int32 AmmoRounds = 48;

	virtual FName GetCategoryName() const override { return TEXT("Game"); }
};
