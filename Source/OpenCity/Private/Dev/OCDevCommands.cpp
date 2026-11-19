// Dev-only console commands and a timed command script, for scripted smoke tests of
// gameplay paths that need a running game (enter/drive/exit). Compiled out of Shipping.
//
//   -ocdevscript="2:oc.dev.status;3:oc.dev.interact;8:quit"
//   runs each command at the given seconds after the first world starts playing.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "OCLog.h"
#include "Missions/OCMissionData.h"
#include "Missions/OCMissionSubsystem.h"
#include "Population/OCPopulationSubsystem.h"
#include "Population/OCPedestrian.h"
#include "Combat/OCWeaponComponent.h"
#include "Wanted/OCWantedSubsystem.h"
#include "Combat/OCCombatSubsystem.h"
#include "UI/OCHUD.h"
#include "Game/OCSaveSubsystem.h"
#include "Game/OCEconomySubsystem.h"
#include "Damage/OCDamageable.h"
#include "Player/OCInteractionComponent.h"
#include "TimerManager.h"
#include "Containers/Ticker.h"
#include "Vehicles/OCMotorbike.h"
#include "Vehicles/OCVehicle.h"
#include "Vehicles/OCVehicleComponents.h"
#include "Engine/GameInstance.h"
#include "Progression/OCProgressionSubsystem.h"

namespace OCDev
{
	APawn* PlayerPawn(UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? PC->GetPawn() : nullptr;
	}

	void Status(const TArray<FString>& Args, UWorld* World)
	{
		const APawn* P = PlayerPawn(World);
		if (!P)
		{
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV status: no player pawn"));
			return;
		}
		FString Extra;
		if (const AOCVehicle* V = Cast<AOCVehicle>(P))
		{
			const UChaosVehicleMovementComponent* M = V->GetVehicleMovementComponent();
			Extra = FString::Printf(TEXT(" speed=%.1fkmh gear=%d health=%.0f%% perf=%.2f wrecked=%d radio=%d"),
				V->GetSpeedKmh(), M ? M->GetCurrentGear() : 0, V->GetDamage()->GetHealthFraction() * 100.f,
				V->GetDamage()->GetPerformance(), V->IsWrecked(), V->GetRadio()->GetTuner().GetIndex());
			if (const AOCMotorbike* B = Cast<AOCMotorbike>(V))
			{
				Extra += FString::Printf(TEXT(" lean=%.1f roll=%.1f"), B->GetLeanDegrees(), B->GetActorRotation().Roll);
			}
		}
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV status: pawn=%s loc=%s hidden=%d%s"), *P->GetClass()->GetName(),
			*P->GetActorLocation().ToCompactString(), P->IsHidden(), *Extra);
	}

	void Goto(const TArray<FString>& Args, UWorld* World)
	{
		APawn* P = PlayerPawn(World);
		if (P && Args.Num() >= 3)
		{
			const FVector To(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), FCString::Atof(*Args[2]));
			P->SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV goto %s"), *To.ToCompactString());
		}
	}

	void Interact(const TArray<FString>& Args, UWorld* World)
	{
		APawn* P = PlayerPawn(World);
		UOCInteractionComponent* I = P ? P->FindComponentByClass<UOCInteractionComponent>() : nullptr;
		const bool bOk = I && I->TryInteract();
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV interact: %s"), bOk ? TEXT("ok") : TEXT("nothing"));
	}

	void ExitVehicle(const TArray<FString>& Args, UWorld* World)
	{
		AOCVehicle* V = Cast<AOCVehicle>(PlayerPawn(World));
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV exitvehicle: %s"), V ? TEXT("requested") : TEXT("not in a vehicle"));
		if (V)
		{
			V->RequestExit();
		}
	}

	void Drive(const TArray<FString>& Args, UWorld* World)
	{
		AOCVehicle* V = Cast<AOCVehicle>(PlayerPawn(World));
		UChaosVehicleMovementComponent* M = V ? V->GetVehicleMovementComponent() : nullptr;
		if (!M)
		{
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV drive: not in a vehicle"));
			return;
		}
		const float Throttle = Args.IsValidIndex(0) ? FCString::Atof(*Args[0]) : 0.f;
		const float Steer = Args.IsValidIndex(1) ? FCString::Atof(*Args[1]) : 0.f;
		const float Brake = Args.IsValidIndex(2) ? FCString::Atof(*Args[2]) : 0.f;
		M->SetHandbrakeInput(false);
		M->SetThrottleInput(V->IsWrecked() ? 0.f : Throttle);
		M->SetSteeringInput(Steer);
		M->SetBrakeInput(Brake);
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV drive throttle=%.2f steer=%.2f brake=%.2f"), Throttle, Steer, Brake);
	}

	void Impact(const TArray<FString>& Args, UWorld* World)
	{
		AOCVehicle* V = Cast<AOCVehicle>(PlayerPawn(World));
		if (V && Args.Num() >= 1)
		{
			V->GetDamage()->ApplyImpact(FCString::Atof(*Args[0]));
		}
	}

	void ResetVehicle(const TArray<FString>& Args, UWorld* World)
	{
		if (AOCVehicle* V = Cast<AOCVehicle>(PlayerPawn(World)))
		{
			V->ResetUpright();
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV resetvehicle"));
		}
	}

	/** Roll the driven vehicle over with an angular impulse, to test crash recovery. */
	void Flip(const TArray<FString>& Args, UWorld* World)
	{
		if (AOCVehicle* V = Cast<AOCVehicle>(PlayerPawn(World)))
		{
			const float DegPerSec = Args.IsValidIndex(0) ? FCString::Atof(*Args[0]) : 400.f;
			V->GetMesh()->SetPhysicsAngularVelocityInDegrees(V->GetActorForwardVector() * DegPerSec);
			V->GetMesh()->AddImpulse(FVector(0.f, 0.f, 400.f), NAME_None, /*bVelChange*/ true);
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV flip %.0f deg/s"), DegPerSec);
		}
	}

	/** Tilt the driven vehicle to an exact roll and release it at rest (stabiliser tests). */
	void Tilt(const TArray<FString>& Args, UWorld* World)
	{
		if (AOCVehicle* V = Cast<AOCVehicle>(PlayerPawn(World)))
		{
			const float Roll = Args.IsValidIndex(0) ? FCString::Atof(*Args[0]) : 10.f;
			FRotator R = V->GetActorRotation();
			R.Roll = Roll;
			V->SetActorLocationAndRotation(V->GetActorLocation() + FVector(0.f, 0.f, 15.f), R, false, nullptr, ETeleportType::TeleportPhysics);
			V->GetMesh()->SetPhysicsLinearVelocity(FVector::ZeroVector);
			V->GetMesh()->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV tilt roll=%.1f"), Roll);
		}
	}

	/** View the world from a fixed camera: X Y Z (cm) Pitch Yaw. "oc.dev.viewfrom off" returns to the pawn. */
	void ViewFrom(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (!PC)
		{
			return;
		}
		ACharacter* Body = Cast<ACharacter>(PC->GetPawn());
		if (Args.IsValidIndex(0) && Args[0] == TEXT("off"))
		{
			PC->SetViewTarget(PC->GetPawn());
			if (Body)
			{
				Body->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
			}
			return;
		}
		if (Args.Num() < 5)
		{
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV viewfrom: X Y Z Pitch Yaw [FOV] | off"));
			return;
		}
		if (Body)
		{
			// World Partition streams around the camera: hold the player still so they don't fall
			// through ground that unloads while the camera is elsewhere.
			Body->GetCharacterMovement()->DisableMovement();
		}
		const FVector Loc(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), FCString::Atof(*Args[2]));
		const FRotator Rot(FCString::Atof(*Args[3]), FCString::Atof(*Args[4]), 0.f);
		ACameraActor* Cam = World->SpawnActor<ACameraActor>(Loc, Rot);
		if (Cam)
		{
			Cam->GetCameraComponent()->SetFieldOfView(Args.IsValidIndex(5) ? FCString::Atof(*Args[5]) : 70.f);
			PC->SetViewTarget(Cam);
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV viewfrom %s %s"), *Loc.ToCompactString(), *Rot.ToCompactString());
		}
	}

	/** Frame the possessed pawn (vehicle QA): Dist (cm), Angle (deg from its nose, 0 = in front looking
	 *  back, 180 = behind), Height (cm) [FOV]. The pawn keeps streaming the world around itself. */
	void ViewCar(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn || Args.Num() < 3)
		{
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV viewcar: Dist Angle Height [FOV] (needs a pawn)"));
			return;
		}
		const FVector Target = Pawn->GetActorLocation() + FVector(0.f, 0.f, 80.f);
		const FRotator Facing(0.f, Pawn->GetActorRotation().Yaw + FCString::Atof(*Args[1]), 0.f);
		const FVector Loc = Pawn->GetActorLocation() + Facing.Vector() * FCString::Atof(*Args[0]) + FVector(0.f, 0.f, FCString::Atof(*Args[2]));
		ACameraActor* Cam = World->SpawnActor<ACameraActor>(Loc, (Target - Loc).Rotation());
		if (Cam)
		{
			Cam->GetCameraComponent()->SetFieldOfView(Args.IsValidIndex(3) ? FCString::Atof(*Args[3]) : 50.f);
			PC->SetViewTarget(Cam);
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV viewcar %s looking at %s"), *Loc.ToCompactString(), *Target.ToCompactString());
		}
	}

	/** Trace straight down at layout metres (x east, y north) and log the ground height. */
	void Ground(const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 2)
		{
			return;
		}
		const double X = FCString::Atod(*Args[0]) * 100.0;
		const double Y = -FCString::Atod(*Args[1]) * 100.0;
		FHitResult Hit;
		const bool bHit = World->LineTraceSingleByChannel(Hit, FVector(X, Y, 200000.0), FVector(X, Y, -200000.0), ECC_Visibility);
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV ground %s %s: %s"), *Args[0], *Args[1],
			bHit ? *FString::Printf(TEXT("%.2f m (%s)"), Hit.ImpactPoint.Z / 100.0, *GetNameSafe(Hit.GetActor())) : TEXT("no hit"));
	}

	UOCProgressionSubsystem* Progression(UWorld* World)
	{
		const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		return GI ? GI->GetSubsystem<UOCProgressionSubsystem>() : nullptr;
	}

	void LogProgress(UOCProgressionSubsystem* Prog)
	{
		TArray<FString> Closed;
		for (const FName& G : Prog->GetClosedGates())
		{
			Closed.Add(G.ToString());
		}
		Closed.Sort();
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV progress: completed [%s]; closed gates [%s]"),
			*Prog->GetCompletedMilestones().ToStringSimple(), *FString::Join(Closed, TEXT(", ")));
	}

	/** Complete a story milestone: a full tag, a mission name (Funerale = Story.Mission.Funerale), or "all". */
	void Unlock(const TArray<FString>& Args, UWorld* World)
	{
		UOCProgressionSubsystem* Prog = Progression(World);
		if (!Prog || !Args.IsValidIndex(0))
		{
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV unlock: oc.dev.unlock <Story.Mission.X | X | all>"));
			return;
		}
		if (Args[0].Equals(TEXT("all"), ESearchCase::IgnoreCase))
		{
			Prog->CompleteAllMilestones();
		}
		else
		{
			FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
			if (!Tag.IsValid())
			{
				Tag = FGameplayTag::RequestGameplayTag(FName(TEXT("Story.Mission.") + Args[0]), false);
			}
			if (!Tag.IsValid())
			{
				TArray<FString> Known;
				for (const FGameplayTag& M : Prog->GetScheduledMilestones())
				{
					Known.Add(M.ToString());
				}
				UE_LOG(LogOpenCity, Warning, TEXT("OCDEV unlock: unknown milestone %s (gates wait for: %s)"), *Args[0], *FString::Join(Known, TEXT(", ")));
				return;
			}
			Prog->CompleteMilestone(Tag);
		}
		LogProgress(Prog);
	}

	void Progress(const TArray<FString>& Args, UWorld* World)
	{
		if (UOCProgressionSubsystem* Prog = Progression(World))
		{
			LogProgress(Prog);
		}
	}

	void ResetProgress(const TArray<FString>& Args, UWorld* World)
	{
		if (UOCProgressionSubsystem* Prog = Progression(World))
		{
			Prog->ResetProgress();
			LogProgress(Prog);
		}
	}

	void Radio(const TArray<FString>& Args, UWorld* World)
	{
		if (AOCVehicle* V = Cast<AOCVehicle>(PlayerPawn(World)))
		{
			(Args.IsValidIndex(0) && Args[0] == TEXT("prev")) ? V->GetRadio()->Previous() : V->GetRadio()->Next();
		}
	}

	/** Spawn a vehicle 4 m in front of the player, on the ground: coupe | offroad | bike. */
	void Spawn(const TArray<FString>& Args, UWorld* World)
	{
		APawn* P = PlayerPawn(World);
		const FString Name = Args.IsValidIndex(0) ? Args[0].ToLower() : FString(TEXT("coupe"));
		const FString Bp = Name == TEXT("bike") ? TEXT("Bike") : Name == TEXT("offroad") ? TEXT("Offroad") : TEXT("Coupe");
		UClass* Class = LoadClass<AOCVehicle>(nullptr,
			*FString::Printf(TEXT("/Game/Vehicles/Blueprints/BP_OCVehicle_%s.BP_OCVehicle_%s_C"), *Bp, *Bp));
		if (!P || !Class)
		{
			UE_LOG(LogOpenCity, Warning, TEXT("OCDEV spawn %s: %s"), *Name, P ? TEXT("class not found") : TEXT("no player pawn"));
			return;
		}
		const FRotator Yaw(0.f, P->GetActorRotation().Yaw, 0.f);
		FVector Loc = P->GetActorLocation() + Yaw.Vector() * 400.0;
		FHitResult Hit;
		FCollisionQueryParams Q(TEXT("OCDevSpawn"), false, P);
		if (World->LineTraceSingleByChannel(Hit, Loc + FVector(0, 0, 500), Loc - FVector(0, 0, 2000), ECC_Visibility, Q))
		{
			Loc = Hit.ImpactPoint + FVector(0, 0, 60);
		}
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		const AActor* V = World->SpawnActor<AActor>(Class, Loc, Yaw + FRotator(0.f, 90.f, 0.f), SP);
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV spawn %s: %s"), *Name, V ? *V->GetActorLocation().ToCompactString() : TEXT("failed"));
	}

	FAutoConsoleCommandWithWorldAndArgs CmdUnlock(TEXT("oc.dev.unlock"), TEXT("Complete a story milestone: Story.Mission.X, X, or all."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Unlock));
	FAutoConsoleCommandWithWorldAndArgs CmdProgress(TEXT("oc.dev.progress"), TEXT("Log completed milestones and closed gates."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Progress));
	FAutoConsoleCommandWithWorldAndArgs CmdResetProgress(TEXT("oc.dev.resetprogress"), TEXT("Forget all story progress."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ResetProgress));
	FAutoConsoleCommandWithWorldAndArgs CmdSpawn(TEXT("oc.dev.spawn"), TEXT("Spawn a vehicle in front of the player: coupe | offroad | bike."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Spawn));
	FAutoConsoleCommandWithWorldAndArgs CmdStatus(TEXT("oc.dev.status"), TEXT("Log player pawn state."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Status));
	FAutoConsoleCommandWithWorldAndArgs CmdGoto(TEXT("oc.dev.goto"), TEXT("Teleport the player pawn: X Y Z."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Goto));
	FAutoConsoleCommandWithWorldAndArgs CmdInteract(TEXT("oc.dev.interact"), TEXT("Press interact."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Interact));
	FAutoConsoleCommandWithWorldAndArgs CmdExit(TEXT("oc.dev.exitvehicle"), TEXT("Press exit vehicle."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ExitVehicle));
	FAutoConsoleCommandWithWorldAndArgs CmdDrive(TEXT("oc.dev.drive"), TEXT("Set vehicle inputs: throttle steer brake."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Drive));
	FAutoConsoleCommandWithWorldAndArgs CmdImpact(TEXT("oc.dev.impact"), TEXT("Apply an impact in km/h to the driven vehicle."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Impact));
	FAutoConsoleCommandWithWorldAndArgs CmdReset(TEXT("oc.dev.resetvehicle"), TEXT("Press reset vehicle."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ResetVehicle));
	FAutoConsoleCommandWithWorldAndArgs CmdFlip(TEXT("oc.dev.flip"), TEXT("Roll the driven vehicle over: [deg/s]."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Flip));
	FAutoConsoleCommandWithWorldAndArgs CmdTilt(TEXT("oc.dev.tilt"), TEXT("Tilt the driven vehicle to a roll angle at rest: [deg]."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Tilt));
	FAutoConsoleCommandWithWorldAndArgs CmdViewFrom(TEXT("oc.dev.viewfrom"), TEXT("View from a fixed camera: X Y Z Pitch Yaw [FOV], or 'off'."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ViewFrom));
	FAutoConsoleCommandWithWorldAndArgs CmdViewCar(TEXT("oc.dev.viewcar"), TEXT("Frame the possessed pawn: Dist Angle Height [FOV] (cm, deg from its nose); 'oc.dev.viewfrom off' returns."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&ViewCar));
	FAutoConsoleCommandWithWorldAndArgs CmdGround(TEXT("oc.dev.ground"), TEXT("Log ground height at layout metres: X Y."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Ground));
	FAutoConsoleCommandWithWorldAndArgs CmdRadio(TEXT("oc.dev.radio"), TEXT("Radio next (or 'prev')."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Radio));

	namespace OCDevPopulation
	{
		void Command(const TArray<FString>& Args, UWorld* World)
		{
			UOCPopulationSubsystem* P = World ? World->GetSubsystem<UOCPopulationSubsystem>() : nullptr;
			if (!P) return;
			const FString Verb = Args.Num() >= 1 ? Args[0] : FString();
			if (Verb == TEXT("gunshot") && Args.Num() >= 3)
			{
				const FVector Loc(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), 0.f);
				P->ReportGunshot(Loc);
				UE_LOG(LogOpenCity, Display, TEXT("OCDEV population gunshot at %s"), *Loc.ToCompactString());
			}
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV %s"), *P->DescribeStats());
		}
	}
	FAutoConsoleCommandWithWorldAndArgs CmdPopulation(TEXT("oc.dev.population"), TEXT("Population: stats; gunshot X Y (makes every ped within GunshotRadiusM flee)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&OCDevPopulation::Command));

	UOCMissionSubsystem* Missions(UWorld* World)
	{
		return World ? World->GetSubsystem<UOCMissionSubsystem>() : nullptr;
	}

	/** "Funerale", "DA_Mission_Funerale" or a full object path. */
	UOCMissionData* LoadMission(const FString& Name)
	{
		FString Path = Name;
		if (!Path.StartsWith(TEXT("/")))
		{
			const FString Asset = Path.StartsWith(TEXT("DA_Mission_")) ? Path : TEXT("DA_Mission_") + Path;
			Path = FString::Printf(TEXT("/Game/Missions/%s.%s"), *Asset, *Asset);
		}
		return LoadObject<UOCMissionData>(nullptr, *Path);
	}

	/** oc.dev.mission start <Name> | status | complete | abort | retry */
	void MissionCommand(const TArray<FString>& Args, UWorld* World)
	{
		UOCMissionSubsystem* M = Missions(World);
		if (!M)
		{
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV mission: no mission subsystem in this world"));
			return;
		}
		const FString Verb = Args.Num() > 0 ? Args[0] : TEXT("status");
		if (Verb == TEXT("start") && Args.IsValidIndex(1))
		{
			UOCMissionData* Data = M->FindMission(Args[1]);
			if (!Data) Data = LoadMission(Args[1]);
			if (!Data)
			{
				UE_LOG(LogOpenCity, Warning, TEXT("OCDEV mission: %s is not a mission data asset"), *Args[1]);
				return;
			}
			const bool bStarted = M->StartMission(Data);
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV mission: start %s: %s"), *Data->GetName(), bStarted ? TEXT("ok") : TEXT("refused"));
		}
		else if (Verb == TEXT("complete"))
		{
			M->ForceComplete();
		}
		else if (Verb == TEXT("abort"))
		{
			M->AbortMission();
		}
		else if (Verb == TEXT("retry"))
		{
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV mission: retry %s"), M->RetryFromCheckpoint() ? TEXT("ok") : TEXT("nothing to retry"));
		}
		else if (Verb == TEXT("list"))
		{
			for (const UOCMissionData* D : M->GetCampaign())
			{
				UE_LOG(LogOpenCity, Display, TEXT("OCDEV mission %2d %-20s %s"), D->StoryIndex, *D->DisplayName.ToString(),
					M->IsCompleted(D) ? TEXT("done") : M->GetAvailableMissions().Contains(D) ? TEXT("AVAILABLE") : TEXT("locked"));
			}
		}
		else if (Verb != TEXT("status"))
		{
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV mission: start <Funerale|StradaCostiera|LaFornace|path> | status | complete | abort | retry"));
		}
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV mission: %s"), *M->Describe());
	}

	FAutoConsoleCommandWithWorldAndArgs CmdMission(TEXT("oc.dev.mission"), TEXT("Mission: start <Name> | status | complete | abort | retry."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&MissionCommand));

	/** oc.dev.weapon [status] | fire [N] | aimped | reload | give <ammo> */
	void WeaponCommand(const TArray<FString>& Args, UWorld* World)
	{
		APawn* P = PlayerPawn(World);
		UOCWeaponComponent* W = P ? P->FindComponentByClass<UOCWeaponComponent>() : nullptr;
		if (!W)
		{
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV weapon: the player pawn has no weapon (in a vehicle?)"));
			return;
		}
		const FString Verb = Args.Num() > 0 ? Args[0] : TEXT("status");
		if (Verb == TEXT("fire"))
		{
			// N trigger pulls, spaced by the fire interval so each one is a real shot.
			const int32 N = Args.IsValidIndex(1) ? FMath::Max(1, FCString::Atoi(*Args[1])) : 1;
			const float Gap = W->GetEquippedWeapon() ? 1.05f / FMath::Max(W->GetEquippedWeapon()->FireRate, 0.1f) : 0.3f;
			const TWeakObjectPtr<UOCWeaponComponent> WeakW(W);
			for (int32 i = 0; i < N; ++i)
			{
				FTimerHandle H;
				World->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([WeakW]()
				{
					if (UOCWeaponComponent* Wc = WeakW.Get())
					{
						Wc->Fire();
						Wc->StopFire();
					}
				}), 0.01f + i * Gap, false);
			}
		}
		else if (Verb == TEXT("aimped"))
		{
			// Turn the player's view onto the nearest live pedestrian (scripted shooting tests).
			UOCPopulationSubsystem* Pop = World->GetSubsystem<UOCPopulationSubsystem>();
			APlayerController* PC = World->GetFirstPlayerController();
			// The nearest ped within 50 m that the camera can actually see (no building in between).
			AOCPedestrian* Ped = nullptr;
			if (Pop && PC)
			{
				FVector ViewLoc;
				FRotator ViewRot;
				PC->GetPlayerViewPoint(ViewLoc, ViewRot);
				double Best = 5000.0;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(OCDevAim), false, P);
				FCollisionObjectQueryParams Objects(ECC_WorldStatic);
				Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
				for (AOCPedestrian* Cand : Pop->GetActivePeds())
				{
					const double D = FVector::Dist(Cand->GetActorLocation(), P->GetActorLocation());
					FHitResult Block;
					if (D < Best && !World->LineTraceSingleByObjectType(Block, ViewLoc, Cand->GetActorLocation(), Objects, Q)
						&& !World->LineTraceSingleByObjectType(Block, P->GetPawnViewLocation(), Cand->GetActorLocation(), Objects, Q))
					{
						Best = D;
						Ped = Cand;
					}
				}
				if (!Ped)
				{
					// Nobody in sight: step up to 6 m from the nearest ped (scripted tests need a clear shot).
					if (AOCPedestrian* Near = Pop->FindNearestPed(P->GetActorLocation(), 30000.0))
					{
						const FVector Away = (P->GetActorLocation() - Near->GetActorLocation()).GetSafeNormal2D();
						P->SetActorLocation(Near->GetActorLocation() + Away * 600.0 + FVector(0.0, 0.0, 60.0), false, nullptr, ETeleportType::TeleportPhysics);
						Ped = Near;
					}
				}
			}
			if (Ped && PC)
			{
				// The camera orbits as the view turns, so re-aim over a few frames until its line passes through the ped.
				const TWeakObjectPtr<APlayerController> WeakPC(PC);
				const TWeakObjectPtr<AOCPedestrian> WeakPed(Ped);
				for (int32 i = 0; i < 4; ++i)
				{
					FTimerHandle H;
					World->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([WeakPC, WeakPed]()
					{
						if (WeakPC.IsValid() && WeakPed.IsValid())
						{
							FVector ViewLoc;
							FRotator ViewRot;
							WeakPC->GetPlayerViewPoint(ViewLoc, ViewRot);
							WeakPC->SetControlRotation((WeakPed->GetActorLocation() - ViewLoc).Rotation());
						}
					}), 0.01f + i * 0.1f, false);
				}
				UE_LOG(LogOpenCity, Display, TEXT("OCDEV weapon: aiming at %s, %.1f m away"), *Ped->GetName(),
					FVector::Dist(Ped->GetActorLocation(), P->GetActorLocation()) / 100.0);
			}
			else
			{
				UE_LOG(LogOpenCity, Display, TEXT("OCDEV weapon: no pedestrian within 50 m"));
			}
		}
		else if (Verb == TEXT("reload"))
		{
			W->Reload();
		}
		else if (Verb == TEXT("give") && Args.IsValidIndex(1))
		{
			W->AddAmmo(FCString::Atoi(*Args[1]));
		}
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV weapon: %s mag %d reserve %d reloading %d shots %d"),
			W->GetEquippedWeapon() ? *W->GetEquippedWeapon()->GetName() : TEXT("unarmed"),
			W->GetAmmoInMagazine(), W->GetAmmoReserve(), W->IsReloading(), W->GetShotsFired());
	}

	FAutoConsoleCommandWithWorldAndArgs CmdWeapon(TEXT("oc.dev.weapon"), TEXT("Weapon: status | fire [N] | aimped | reload | give <rounds>."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&WeaponCommand));

	/** oc.dev.wanted [status] | clear | crime <gunshot|murder|...> */
	void WantedCommand(const TArray<FString>& Args, UWorld* World)
	{
		UOCWantedSubsystem* Wanted = World ? World->GetSubsystem<UOCWantedSubsystem>() : nullptr;
		if (!Wanted)
		{
			return;
		}
		const FString Verb = Args.Num() > 0 ? Args[0] : TEXT("status");
		if (Verb == TEXT("clear"))
		{
			Wanted->ClearHeat();
		}
		else if (Verb == TEXT("crime") && Args.IsValidIndex(1))
		{
			const FString C = Args[1].ToLower();
			const EOCrime Crime = C == TEXT("gunshot") ? EOCrime::Gunshot : C == TEXT("assault") ? EOCrime::Assault
				: C == TEXT("murder") ? EOCrime::Murder : C == TEXT("theft") ? EOCrime::VehicleTheft : EOCrime::RecklessDriving;
			APawn* P = PlayerPawn(World);
			Wanted->ReportCrime(Crime, P ? P->GetActorLocation() : FVector::ZeroVector, P, 1.f);
		}
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV wanted: level %d heat %.2f zones %d"), (int32)Wanted->GetHeatLevel(),
			Wanted->GetHeat(), Wanted->GetSearchZones().Num());
	}

	FAutoConsoleCommandWithWorldAndArgs CmdWanted(TEXT("oc.dev.wanted"), TEXT("Wanted: status | clear | crime <gunshot|assault|murder|theft|reckless>."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&WantedCommand));

	/** oc.dev.combat [stats] | spawn N [gang|police|ally] [dist_m] | clear */
	void CombatCommand(const TArray<FString>& Args, UWorld* World)
	{
		UOCCombatSubsystem* Combat = World ? World->GetSubsystem<UOCCombatSubsystem>() : nullptr;
		APawn* P = PlayerPawn(World);
		if (!Combat || !P) return;
		const FString Verb = Args.Num() > 0 ? Args[0] : TEXT("stats");
		if (Verb == TEXT("spawn"))
		{
			const int32 N = Args.IsValidIndex(1) ? FCString::Atoi(*Args[1]) : 3;
			const FString F = Args.IsValidIndex(2) ? Args[2] : TEXT("gang");
			const EOCFaction Faction = F == TEXT("police") ? EOCFaction::Police : F == TEXT("ally") ? EOCFaction::Ally : EOCFaction::Gang;
			const float Dist = Args.IsValidIndex(3) ? FCString::Atof(*Args[3]) * 100.f : 1500.f;
			const FVector Fwd = P->GetActorForwardVector().GetSafeNormal2D();
			Combat->SpawnGroup(TEXT("Dev"), Faction, P->GetActorLocation() + Fwd * Dist, N, 500.f, TEXT("Dev"));
		}
		else if (Verb == TEXT("clear"))
		{
			Combat->DespawnAll();
		}
		const IOCDamageable* D = Cast<IOCDamageable>(P);
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV %s; player health %.0f%%"), *Combat->DescribeStats(), D ? D->GetHealthFraction() * 100.f : -1.f);
	}

	FAutoConsoleCommandWithWorldAndArgs CmdCombat(TEXT("oc.dev.combat"), TEXT("Combat: stats | spawn N [gang|police|ally] [dist_m] | clear."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&CombatCommand));

	/** oc.dev.hurt N: damage the player pawn. */
	void Hurt(const TArray<FString>& Args, UWorld* World)
	{
		if (IOCDamageable* D = Cast<IOCDamageable>(PlayerPawn(World)))
		{
			D->ApplyDamage(Args.IsValidIndex(0) ? FCString::Atof(*Args[0]) : 50.f, FVector::ZeroVector, nullptr);
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV hurt: health %.0f%%"), D->GetHealthFraction() * 100.f);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs CmdHurt(TEXT("oc.dev.hurt"), TEXT("Damage the player: N."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Hurt));

	/** oc.dev.ui title | pause | map | close */
	void UiCommand(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AOCHUD* Hud = PC ? Cast<AOCHUD>(PC->GetHUD()) : nullptr;
		if (!Hud)
		{
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV ui: no OpenCity HUD"));
			return;
		}
		const FString Verb = Args.Num() > 0 ? Args[0] : TEXT("close");
		if (Verb == TEXT("title")) Hud->OpenTitle();
		else if (Verb == TEXT("pause")) Hud->TogglePause();
		else if (Verb == TEXT("map")) Hud->ToggleMap();
		else Hud->CloseMenus();
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV ui %s: menu open %d, paused %d"), *Verb, Hud->IsMenuOpen(), World->IsPaused());
	}

	FAutoConsoleCommandWithWorldAndArgs CmdUi(TEXT("oc.dev.ui"), TEXT("Screens: title | pause | map | close."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&UiCommand));

	/** oc.dev.save save Slot | load Slot | list | new */
	void SaveCommand(const TArray<FString>& Args, UWorld* World)
	{
		UOCSaveSubsystem* S = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UOCSaveSubsystem>() : nullptr;
		if (!S) return;
		const FString Verb = Args.Num() > 0 ? Args[0] : TEXT("list");
		const FString Slot = Args.IsValidIndex(1) ? Args[1] : TEXT("Slot1");
		if (Verb == TEXT("save"))
		{
			const FText Why = S->CanSave(World);
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV save %s: %s"), *Slot, S->Save(World, Slot) ? TEXT("ok") : *Why.ToString());
		}
		else if (Verb == TEXT("load"))
		{
			FText Error;
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV load %s: %s"), *Slot, S->Load(World, Slot, Error) ? TEXT("ok") : *Error.ToString());
		}
		else if (Verb == TEXT("new"))
		{
			S->NewGame(World);
		}
		for (const FString& Sl : { FString(UOCSaveSubsystem::AutosaveSlot), FString(TEXT("Slot1")), FString(TEXT("Slot2")), FString(TEXT("Slot3")) })
		{
			UE_LOG(LogOpenCity, Display, TEXT("OCDEV slot %s: %s"), *Sl, *S->DescribeSlot(Sl));
		}
	}

	FAutoConsoleCommandWithWorldAndArgs CmdSave(TEXT("oc.dev.save"), TEXT("Saves: save Slot | load Slot | list | new."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SaveCommand));

	/** Runs -ocdevscript once, on the first tick of the first game world that has begun play. */
	void StartScript(UWorld* World, const FString& Script)
	{
		TArray<FString> Steps;
		Script.ParseIntoArray(Steps, TEXT(";"));
		UE_LOG(LogOpenCity, Display, TEXT("OCDEV script: %d steps on %s"), Steps.Num(), *World->GetMapName());
		const TWeakObjectPtr<UWorld> WeakWorld(World);
		for (const FString& Step : Steps)
		{
			FString When, Cmd;
			if (!Step.Split(TEXT(":"), &When, &Cmd))
			{
				continue;
			}
			// Core ticker, real time: steps keep running while a menu has paused the game.
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakWorld, Cmd](float)
			{
				if (UWorld* W = WeakWorld.Get())
				{
					UE_LOG(LogOpenCity, Display, TEXT("OCDEV run: %s"), *Cmd);
					// Through the player's console like a typed command, so viewport commands
					// (HighResShot, stat ...) work too; fall back to the engine without a player.
					if (APlayerController* PC = W->GetFirstPlayerController())
					{
						PC->ConsoleCommand(Cmd, /*bWriteToLog*/ true);
					}
					else
					{
						GEngine->Exec(W, *Cmd);
					}
				}
				return false; // once
			}), FMath::Max(0.01f, FCString::Atof(*When)));
		}
	}

	struct FScriptRunner
	{
		FScriptRunner()
		{
			FWorldDelegates::OnWorldTickStart.AddLambda([](UWorld* World, ELevelTick, float)
			{
				static bool bStarted = false;
				if (bStarted || !World || !World->IsGameWorld() || !World->HasBegunPlay())
				{
					return;
				}
				FString Script;
				if (FParse::Value(FCommandLine::Get(), TEXT("ocdevscript="), Script, /*bShouldStopOnSeparator*/ false))
				{
					bStarted = true;
					StartScript(World, Script);
				}
			});
		}
	};
	static FScriptRunner GScriptRunner;
}

#endif // !UE_BUILD_SHIPPING
