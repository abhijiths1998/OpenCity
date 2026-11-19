#include "Missions/OCMissionMarker.h"
#include "Missions/OCMissionData.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AOCMissionMarker::AOCMissionMarker()
{
	PrimaryActorTick.bCanEverTick = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Ring = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ring"));
	Ring->SetupAttachment(RootComponent);
	Beacon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beacon"));
	Beacon->SetupAttachment(RootComponent);
	for (UStaticMeshComponent* C : { Ring.Get(), Beacon.Get() })
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetCanEverAffectNavigation(false);
		if (Cylinder.Succeeded())
		{
			C->SetStaticMesh(Cylinder.Object);
		}
	}
	SetActorHiddenInGame(true);
}

void AOCMissionMarker::Show(const UOCMissionData* InMission, const FVector& Ground, float RadiusCm, const FLinearColor& Colour)
{
	Mission = InMission;
	bShown = true;
	bArmed = true;
	SetActorLocation(Ground + FVector(0.0, 0.0, 3.0));
	// The engine cylinder is 100 cm across and tall, pivot at its centre.
	Ring->SetRelativeScale3D(FVector(RadiusCm / 50.0, RadiusCm / 50.0, 0.04));
	Beacon->SetRelativeScale3D(FVector(0.25, 0.25, 9.0));
	Beacon->SetRelativeLocation(FVector(0.0, 0.0, 450.0)); // a 9 m column standing on the ring
	for (UStaticMeshComponent* C : { Ring.Get(), Beacon.Get() })
	{
		if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(0))
		{
			M->SetVectorParameterValue(TEXT("Color"), Colour);
		}
	}
	SetActorHiddenInGame(false);
}

void AOCMissionMarker::Hide()
{
	bShown = false;
	SetActorHiddenInGame(true);
}
