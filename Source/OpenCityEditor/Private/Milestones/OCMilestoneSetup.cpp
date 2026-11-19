// Milestone assets and test maps (formerly OCMilestone -steps=m0, OCMilestone -steps=m1, OCMilestone -steps=m2,
// OCMilestone -steps=verify-m1 and OCMilestone -steps=verify-m2).
#include "Milestones/OCMilestoneCommon.h"
#include "OCMilestoneCommandlet.h"

#include "Animation/AnimBlueprint.h"
#include "BlueprintEditorLibrary.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "EditorAssetLibrary.h"
#include "Engine/Blueprint.h"
#include "Engine/PointLight.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EnhancedActionKeyMapping.h"
#include "Game/OCGameMode.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerStart.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "LevelEditorSubsystem.h"
#include "OCEditorHelpers.h"
#include "OCLog.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "StaticMeshAttributes.h"
#include "Player/OCCharacter.h"
#include "Player/OCCharacterAnimInstance.h"
#include "Player/OCInputConfig.h"
#include "Subsystems/EditorActorSubsystem.h"
#include "Vehicles/OCMotorbike.h"
#include "Vehicles/OCVehicle.h"
#include "Vehicles/OCVehicleData.h"
#include "Missions/OCMissionData.h"
#include "Missions/OCObjective.h"
#include "Combat/OCProjectile.h"
#include "Combat/OCWeaponComponent.h"
#include "Combat/OCWeaponData.h"

namespace OCMilestone
{
	namespace
	{
		const TCHAR* InputDir = TEXT("/Game/Core/Input");
		const TCHAR* VehDir = TEXT("/Game/Vehicles");

		UClass* PerfPathClass()
		{
			UClass* C = StaticLoadClass(AActor::StaticClass(), nullptr, TEXT("/Script/OpenCity.OCPerfCameraPath"));
			if (!C)
			{
				UE_LOG(LogOpenCity, Fatal, TEXT("OCPerfCameraPath class not found"));
			}
			return C;
		}

		// ---- M0 --------------------------------------------------------------------------------

		/** Sky, sun, fog, clouds, sky light, ground and the perf camera path. */
		void M0Environment()
		{
			Daylight(FString(), -35.0, 40.0);   // sun 35 deg up; default fog
			OCEd::Spawn(StaticLoadClass(AActor::StaticClass(), nullptr, TEXT("/Script/Engine.VolumetricCloud")), FVector::ZeroVector, FRotator::ZeroRotator, TEXT("VolumetricCloud"));
			// A 400 m slab of the engine cube (top at z=0). The flat Plane mesh has no collision, so the walking
			// player (default game mode since M1) fell through it.
			Block(TEXT("Ground"), FVector(0, 0, -50), FVector(40000, 40000, 100), FRotator::ZeroRotator, FString());
			OCEd::Spawn(PerfPathClass(), FVector::ZeroVector, FRotator::ZeroRotator, TEXT("PerfCameraPath"));
		}

		/** A 30 x 30 field of Nanite spheres and 24 shadow-casting point lights. */
		void M0Stress(UStaticMesh* Mesh)
		{
			const double Spacing = 600.0;
			const int32 Grid = 30;
			const double Offset = (Grid - 1) * Spacing / 2;
			for (int32 X = 0; X < Grid; ++X)
			{
				for (int32 Y = 0; Y < Grid; ++Y)
				{
					AStaticMeshActor* A = CastChecked<AStaticMeshActor>(OCEd::Spawn(AStaticMeshActor::StaticClass(), FVector(X * Spacing - Offset, Y * Spacing - Offset, 150),
						FRotator::ZeroRotator, FString(), TEXT("StressMeshes")));
					A->GetStaticMeshComponent()->SetStaticMesh(Mesh);
					const double Scale = 1.5 + 2.0 * (((X * 7 + Y * 13) % 10) / 10.0);
					A->SetActorScale3D(FVector(Scale));
				}
			}
			for (int32 i = 0; i < 24; ++i)
			{
				const double Angle = 2 * PI * i / 24;
				AActor* L = OCEd::Spawn(APointLight::StaticClass(), FVector(4000 * FMath::Cos(Angle), 4000 * FMath::Sin(Angle), 400), FRotator::ZeroRotator,
					FString::Printf(TEXT("StressLight_%02d"), i), TEXT("StressLights"));
				UPointLightComponent* C = L->FindComponentByClass<UPointLightComponent>();
				OCEd::SetProp(C, TEXT("Mobility"), TEXT("Movable"));
				OCEd::SetProp(C, TEXT("Intensity"), TEXT("5000.0"));
				OCEd::SetProp(C, TEXT("AttenuationRadius"), TEXT("2500.0"));
				OCEd::SetProp(C, TEXT("CastShadows"), TEXT("True"));
			}
			OCEd::Log(TEXT("oc_m0"), FString::Printf(TEXT("stress content: %d Nanite meshes, 24 shadowed lights"), Grid * Grid));
		}

		// ---- M2 helpers ------------------------------------------------------------------------

		/** (radius, width) in cm from a wheel mesh's bounds: the largest extent is the diameter. */
		TPair<float, float> WheelSize(const FString& Path)
		{
			const FVector E = CastChecked<UStaticMesh>(OCEd::Require(Path))->GetBounds().BoxExtent;
			TArray<double> Dims = { E.X * 2, E.Y * 2, E.Z * 2 };
			Dims.Sort();
			return { float(Dims[2] / 2.0), float(Dims[0]) };
		}

		struct FWheel { float Friction = 3.0f, Spring = 250.0f, Raise = 10.0f, Drop = 10.0f, Brake = 1500.0f; };

		UClass* MakeWheel(const FString& Name, EAxleType Axle, float Radius, float Width, float SteerDeg, bool bEngine, bool bHandbrake, const FWheel& W = FWheel())
		{
			UBlueprint* Bp = Blueprint(Name, FString(VehDir) / TEXT("Wheels"), UChaosVehicleWheel::StaticClass(), TEXT("oc_m2"));
			UChaosVehicleWheel* C = CastChecked<UChaosVehicleWheel>(Cdo(Bp));
			C->Modify();
			C->AxleType = Axle;
			C->WheelRadius = Radius;
			C->WheelWidth = Width;
			C->MaxSteerAngle = SteerDeg;
			C->bAffectedBySteering = SteerDeg > 0.0f;
			C->bAffectedByEngine = bEngine;
			C->bAffectedByHandbrake = bHandbrake;
			C->bAffectedByBrake = true;
			C->FrictionForceMultiplier = W.Friction;
			C->SpringRate = W.Spring;
			C->SuspensionMaxRaise = W.Raise;
			C->SuspensionMaxDrop = W.Drop;
			C->MaxBrakeTorque = W.Brake;
			C->MaxHandBrakeTorque = bHandbrake ? W.Brake * 2.0f : 0.0f;
			C->PostEditChange();
			OCEd::Save(Bp);
			return Bp->GeneratedClass;
		}

		TArray<FChaosWheelSetup> WheelSetups(const TArray<TPair<UClass*, const TCHAR*>>& In)
		{
			TArray<FChaosWheelSetup> Out;
			for (const TPair<UClass*, const TCHAR*>& W : In)
			{
				FChaosWheelSetup S;
				S.WheelClass = W.Key;
				S.BoneName = W.Value;
				Out.Add(S);
			}
			return Out;
		}

		FVehicleEngineConfig Engine(float Torque, float MaxRpm, float IdleRpm)
		{
			FVehicleEngineConfig E;
			E.MaxTorque = Torque;
			E.MaxRPM = MaxRpm;
			E.EngineIdleRPM = IdleRpm;
			return E;
		}

		FVehicleTransmissionConfig Transmission(const TArray<float>& Forward, float Final, float Up, float Down)
		{
			FVehicleTransmissionConfig T;
			T.bUseAutomaticGears = true;
			T.bUseAutoReverse = true;
			T.ForwardGearRatios = Forward;
			T.ReverseGearRatios = { 3.0f };
			T.FinalRatio = Final;
			T.ChangeUpRPM = Up;
			T.ChangeDownRPM = Down;
			T.GearChangeTime = 0.3f;
			return T;
		}

		FVehicleDifferentialConfig Differential(EVehicleDifferential Kind, float Split = 0.5f)
		{
			FVehicleDifferentialConfig D;
			D.DifferentialType = Kind;
			D.FrontRearSplit = Split;
			return D;
		}

		FOCVehicleCameraSettings Camera(float Arm, float Height, float FovRest = 85.0f, float FovSpeed = 100.0f, float FullKmh = 180.0f)
		{
			FOCVehicleCameraSettings C;
			C.ArmLength = Arm;
			C.SocketOffset = FVector(0, 0, Height);
			C.Pitch = -10.0f;
			C.FovAtRest = FovRest;
			C.FovAtSpeed = FovSpeed;
			C.FovFullSpeedKmh = FullKmh;
			return C;
		}

		TArray<FVector2D> Points(std::initializer_list<FVector2D> P) { return TArray<FVector2D>(P); }

		/** A visual part; Rot as an FRotator. */
		FOCVehiclePart Part(const FString& MeshPath, const TCHAR* Bone = TEXT("None"), const FRotator& Rot = FRotator::ZeroRotator)
		{
			FOCVehiclePart P;
			P.Mesh = CastChecked<UStaticMesh>(OCEd::Require(MeshPath));
			P.Bone = Bone;
			P.Rotation = Rot;
			return P;
		}

		/** Four wheels; right-hand ones turned 180 degrees so the rim faces out. Roll/Yaw turn the wheel mesh onto
		 *  the bone's axle: the coupe's Phys_Wheel_* bones have Z forward, Y up and X across the car, so its wheels
		 *  need yaw -90, rim out (without it the tyres lay flat, axle up, under the body). */
		TArray<FOCVehiclePart> WheelParts(const FString& MeshPath, const TArray<const TCHAR*>& Bones, double Roll = 0.0, double Yaw = 0.0)
		{
			TArray<FOCVehiclePart> Out;
			for (const TCHAR* B : Bones)
			{
				const FString S(B);
				const bool bRight = S.EndsWith(TEXT("FR"), ESearchCase::CaseSensitive) || S.EndsWith(TEXT("BR"), ESearchCase::CaseSensitive) || S.EndsWith(TEXT("RR"), ESearchCase::CaseSensitive);
				Out.Add(Part(MeshPath, B, FRotator(0.0, bRight ? Yaw + 180.0 : Yaw, Roll)));
			}
			return Out;
		}

		UOCVehicleData* VehicleData(const FString& Name, const FString& Display)
		{
			UOCVehicleData* D = CastChecked<UOCVehicleData>(OCEd::GetOrCreateDataAsset(Name, FString(VehDir) / TEXT("Data"), UOCVehicleData::StaticClass(), TEXT("oc_m2")));
			D->Modify();
			D->DisplayName = FText::FromString(Display);
			return D;
		}

		UClass* AnimClass(const FString& Path)
		{
			return CastChecked<UBlueprint>(OCEd::Require(Path))->GeneratedClass;
		}

		USkeletalMesh* ImportBikeChassis()
		{
			const FString Gltf = OCEd::ProjectDir() / TEXT("SourceArt/Vehicles/Bike/SKM_BikeChassis.gltf");
			if (!FPaths::FileExists(Gltf))
			{
				UE_LOG(LogOpenCity, Fatal, TEXT("missing %s: generate the bike chassis first"), *Gltf);
			}
			USkeletalMesh* Mesh = nullptr;
			for (UObject* O : OCEd::ImportFile(Gltf, FString(VehDir) / TEXT("Bike")))
			{
				if (USkeletalMesh* S = Cast<USkeletalMesh>(O)) { Mesh = S; }
				OCEd::Save(O);
			}
			if (!Mesh)
			{
				UE_LOG(LogOpenCity, Fatal, TEXT("bike chassis import produced no skeletal mesh"));
			}
			UPhysicsAsset* Pa = Mesh->GetPhysicsAsset();
			OCEd::Log(TEXT("oc_m2"), FString::Printf(TEXT("bike chassis mesh %s, physics asset %s"), *Mesh->GetPathName(), Pa ? *Pa->GetPathName() : TEXT("NONE")));
			if (!Pa)
			{
				UE_LOG(LogOpenCity, Fatal, TEXT("bike chassis has no physics asset; Chaos needs one"));
			}
			return Mesh;
		}

		/** SM_SportsCar_Body: a copy of the template's SM_SportsCar whose windows, UV islands of the body-paint slot
		 *  that the paint texture colours dark, sit in their own Glass slot, so they get the rain-aware
		 *  M_Master_CarGlass (M4b). No geometry is added or moved; the template stays untouched (formerly
		 *  Tools/blender/split_car_glass.py, which did the same through an FBX round trip). The islands are found
		 *  by their UV centre, checked against a render: the windshield, both side windows and the rear window. */
		UStaticMesh* MakeCoupeBody()
		{
			const FString Src = FString(VehDir) / TEXT("SportsCar/SM_SportsCar");
			const FString Dst = FString(VehDir) / TEXT("SportsCar/SM_SportsCar_Body");
			UStaticMesh* Template = CastChecked<UStaticMesh>(OCEd::Require(Src));
			UStaticMesh* Mesh = OCEd::Load<UStaticMesh>(Dst);
			if (!Mesh)
			{
				Mesh = Cast<UStaticMesh>(UEditorAssetLibrary::DuplicateAsset(Src, Dst));
			}
			else
			{
				// Rebuild in place (the coupe data references it): the template's mesh, LODs and slots.
				Mesh->Modify();
				Mesh->SetNumSourceModels(Template->GetNumSourceModels());
				for (int32 Lod = 0; Lod < Template->GetNumSourceModels(); ++Lod)
				{
					Mesh->GetSourceModel(Lod).BuildSettings = Template->GetSourceModel(Lod).BuildSettings;
					Mesh->GetSourceModel(Lod).ReductionSettings = Template->GetSourceModel(Lod).ReductionSettings;
					*Mesh->CreateMeshDescription(Lod) = *Template->GetMeshDescription(Lod);
					Mesh->CommitMeshDescription(Lod);
				}
				Mesh->SetStaticMaterials(Template->GetStaticMaterials());
			}
			if (!Mesh)
			{
				UE_LOG(LogOpenCity, Fatal, TEXT("could not copy %s"), *Src);
			}
			FMeshDescription* Md = Mesh->GetMeshDescription(0);
			FStaticMeshAttributes Attr(*Md);
			TPolygonGroupAttributesRef<FName> SlotNames = Attr.GetPolygonGroupMaterialSlotNames();
			TVertexInstanceAttributesConstRef<FVector2f> Uvs = Attr.GetVertexInstanceUVs();
			FPolygonGroupID Body = INDEX_NONE;
			for (const FPolygonGroupID G : Md->PolygonGroups().GetElementIDs())
			{
				if (SlotNames[G].ToString().StartsWith(TEXT("MI_SportsCarBody"), ESearchCase::CaseSensitive)) { Body = G; }
			}
			if (Body == INDEX_NONE)
			{
				UE_LOG(LogOpenCity, Fatal, TEXT("SM_SportsCar has no MI_SportsCarBody slot"));
			}
			// UV-space centres of the glass islands (Blender's V up; Unreal's V is 1 - v).
			const TPair<const TCHAR*, FVector2D> GlassUv[] = { { TEXT("windshield"), FVector2D(0.155, 0.949) }, { TEXT("rear"), FVector2D(0.272, 0.946) },
				{ TEXT("side_right"), FVector2D(0.034, 0.917) }, { TEXT("side_left"), FVector2D(0.072, 0.919) } };
			constexpr double Tol = 0.02;
			auto Key = [&Uvs](FVertexInstanceID V) { const FVector2f T = Uvs.Get(V, 0); return FIntPoint(FMath::RoundToInt(T.X * 1e5), FMath::RoundToInt(T.Y * 1e5)); };
			// The vertex instance a triangle uses at a vertex.
			auto InstanceAt = [Md](FTriangleID T, FVertexID V)
			{
				for (const FVertexInstanceID I : Md->GetTriangleVertexInstances(T)) { if (Md->GetVertexInstanceVertex(I) == V) { return I; } }
				return FVertexInstanceID(INDEX_NONE);
			};
			// Triangles of the body slot grouped by UV island: neighbours across an edge whose two UVs match.
			TSet<FTriangleID> Seen;
			TArray<TArray<FTriangleID>> Islands;
			for (const FTriangleID T0 : Md->GetPolygonGroupTriangles(Body))
			{
				if (Seen.Contains(T0)) { continue; }
				TArray<FTriangleID>& Comp = Islands.AddDefaulted_GetRef();
				TArray<FTriangleID> Stack = { T0 };
				Seen.Add(T0);
				while (!Stack.IsEmpty())
				{
					const FTriangleID T = Stack.Pop();
					Comp.Add(T);
					for (const FEdgeID E : Md->GetTriangleEdges(T))
					{
						const FVertexID A = Md->GetEdgeVertex(E, 0), B = Md->GetEdgeVertex(E, 1);
						for (const FTriangleID N : Md->GetEdgeConnectedTriangleIDs(E))
						{
							if (Seen.Contains(N) || Md->GetTrianglePolygonGroup(N) != Body) { continue; }
							const TSet<FIntPoint> Mine = { Key(InstanceAt(T, A)), Key(InstanceAt(T, B)) };
							const TSet<FIntPoint> Theirs = { Key(InstanceAt(N, A)), Key(InstanceAt(N, B)) };
							if (Mine.Num() == Theirs.Num() && Mine.Includes(Theirs))
							{
								Seen.Add(N);
								Stack.Add(N);
							}
						}
					}
				}
			}
			const FPolygonGroupID Glass = Md->CreatePolygonGroup();
			SlotNames[Glass] = TEXT("Glass");
			TMap<FString, int32> Found;
			for (const TArray<FTriangleID>& Comp : Islands)
			{
				FBox2D Box(ForceInit);
				for (const FTriangleID T : Comp)
				{
					for (const FVertexInstanceID I : Md->GetTriangleVertexInstances(T)) { const FVector2f Uv = Uvs.Get(I, 0); Box += FVector2D(Uv.X, 1.0 - Uv.Y); }
				}
				const FVector2D C = Box.GetCenter();
				for (const auto& G : GlassUv)
				{
					if (FMath::Abs(C.X - G.Value.X) < Tol && FMath::Abs(C.Y - G.Value.Y) < Tol)
					{
						Found.Add(G.Key, Comp.Num());
						for (const FTriangleID T : Comp) { Md->SetPolygonPolygonGroup(Md->GetTrianglePolygon(T), Glass); }
					}
				}
			}
			if (Found.Num() != UE_ARRAY_COUNT(GlassUv))
			{
				UE_LOG(LogOpenCity, Fatal, TEXT("coupe body: found %d of 4 glass islands"), Found.Num());
			}
			Mesh->Modify();
			Mesh->GetStaticMaterials().Add(FStaticMaterial(CastChecked<UMaterialInterface>(OCEd::Require(TEXT("/Game/Materials/M_Master_CarGlass"))), TEXT("Glass"), TEXT("Glass")));
			Mesh->CommitMeshDescription(0);
			Mesh->GetNaniteSettings().bEnabled = true;
			// Body paint: M_Master_CarPaint's instance; the chassis keeps the template material.
			const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
			for (int32 i = 0; i < Slots.Num(); ++i)
			{
				if (Slots[i].MaterialSlotName.ToString().StartsWith(TEXT("MI_SportsCarBody"), ESearchCase::CaseSensitive))
				{
					Mesh->SetMaterial(i, CastChecked<UMaterialInterface>(OCEd::Require(FString(VehDir) / TEXT("Materials/MI_CarPaint_SportsCar"))));
				}
			}
			Mesh->PostEditChange();
			OCEd::Save(Mesh);
			TArray<FString> Parts;
			for (const TPair<FString, int32>& F : Found) { Parts.Add(FString::Printf(TEXT("%s %d"), *F.Key, F.Value)); }
			const FVector E = Mesh->GetBounds().BoxExtent;
			OCEd::Log(TEXT("oc_m2"), FString::Printf(TEXT("coupe body %s: glass islands (triangles) %s; extent %.1f x %.1f x %.1f cm"), *Mesh->GetPathName(),
				*FString::Join(Parts, TEXT(", ")), E.X, E.Y, E.Z));
			return Mesh;
		}

		void BuildDrivingMap(const TArray<TPair<FString, UOCVehicleData*>>& Datas)
		{
			const FString MapPath = TEXT("/Game/Maps/Dev/L_DevDriving");
			NewOrClearLevel(MapPath);
			Daylight(TEXT("Lighting"), -40.0, 35.0, 0.004f, 0.05f);
			Block(TEXT("Floor"), FVector(0, 0, -50), FVector(40000, 40000, 100), FRotator::ZeroRotator, TEXT("Ground"));
			OCEd::Spawn(APlayerStart::StaticClass(), FVector(0, 0, 100), FRotator::ZeroRotator, TEXT("PlayerStart"));
			// Vehicles parked side by side in front of the player, facing +X. The data asset is set on each instance
			// explicitly: right after a Blueprint save in the same session, the class can still carry stale (empty)
			// defaults, and placed actors would be saved without data.
			for (int32 i = 0; i < Datas.Num(); ++i)
			{
				UClass* Cls = UEditorAssetLibrary::LoadBlueprintClass(FString(VehDir) / TEXT("Blueprints") / Datas[i].Key);
				AActor* A = OCEd::Spawn(Cls, FVector(600, -500 + i * 500, 60), FRotator::ZeroRotator, Datas[i].Key.Replace(TEXT("BP_OCVehicle_"), TEXT("Vehicle_")), TEXT("Vehicles"));
				OCEd::SetProp(A, TEXT("VehicleData"), Ref(Datas[i].Value));
				if (!CastChecked<AOCVehicle>(A)->GetVehicleData())
				{
					UE_LOG(LogOpenCity, Fatal, TEXT("%s: VehicleData did not stick on the placed actor"), *Datas[i].Key);
				}
			}
			// A clear runway along +X (y -1500..1500) from the start to a crash wall at 60 m. Everything else sits
			// beside it, so scripted runs don't clip props by accident.
			Block(TEXT("CrashWall"), FVector(6000, 0, 150), FVector(100, 3000, 300));
			for (int32 i = 0; i < 6; ++i)   // crash blocks in their own lane at y = -7000
			{
				Block(FString::Printf(TEXT("CrashBlock_%d"), i), FVector(2000 + i * 800, -7000, 75), FVector(150, 150, 150));
			}
			Block(TEXT("Ramp_10deg"), FVector(2000, 3000, 60), FVector(1400, 600, 20), FRotator(-10, 0, 0));   // jump ramps
			Block(TEXT("Ramp_18deg"), FVector(2000, 4500, 110), FVector(1400, 600, 20), FRotator(-18, 0, 0));
			for (int32 i = 0; i < 8; ++i)   // slalom posts every 15 m in the lane at y = -4000
			{
				Block(FString::Printf(TEXT("Slalom_%d"), i), FVector(1500 + i * 1500, -4000 + (i % 2) * 400, 100), FVector(40, 40, 200));
			}
			Block(TEXT("Alley_Left"), FVector(-3000, -150 - 25, 150), FVector(2000, 50, 300));   // a 3 m alley for exit-spot tests
			Block(TEXT("Alley_Right"), FVector(-3000, 150 + 25, 150), FVector(2000, 50, 300));
			// Perf camera: a 25 m circle around the parked vehicles (runs only with -ocperf).
			AActor* Perf = OCEd::Spawn(PerfPathClass(), FVector(600, 0, 0), FRotator::ZeroRotator, TEXT("PerfCameraPath"));
			OCEd::SetProp(Perf, TEXT("CircleRadius"), TEXT("2500.0"));
			OCEd::SetProp(Perf, TEXT("CircleHeight"), TEXT("300.0"));
			SaveCurrentLevel(MapPath, TEXT("oc_m2"));
		}

		struct FVerify
		{
			int32 Fails = 0;
			void Check(const FString& Label, bool bOk, const FString& Detail = FString())
			{
				if (bOk)
				{
					UE_LOG(LogOpenCity, Display, TEXT("OCVERIFY OK   %s %s"), *Label, *Detail);
				}
				else
				{
					++Fails;
					UE_LOG(LogOpenCity, Error, TEXT("OCVERIFY FAIL %s %s"), *Label, *Detail);
				}
			}
		};

		UObject* GetObjectProp(UObject* Obj, const TCHAR* Name)
		{
			FObjectPropertyBase* P = CastField<FObjectPropertyBase>(Obj->GetClass()->FindPropertyByName(Name));
			return P ? P->GetObjectPropertyValue_InContainer(Obj) : nullptr;
		}
	}

	bool SetupM0()
	{
		// An engine sphere copied into /Game with Nanite on (higher poly than BasicShapes).
		const TCHAR* NaniteMesh = TEXT("/Game/Dev/Meshes/SM_Dev_NaniteSphere");
		if (!UEditorAssetLibrary::DoesAssetExist(NaniteMesh) && !UEditorAssetLibrary::DuplicateAsset(TEXT("/Engine/EngineMeshes/Sphere"), NaniteMesh))
		{
			UE_LOG(LogOpenCity, Error, TEXT("could not duplicate /Engine/EngineMeshes/Sphere"));
			return false;
		}
		UStaticMesh* Mesh = CastChecked<UStaticMesh>(OCEd::Require(NaniteMesh));
		if (!Mesh->GetNaniteSettings().bEnabled)
		{
			Mesh->Modify();
			Mesh->GetNaniteSettings().bEnabled = true;
			Mesh->PostEditChange();
			OCEd::Log(TEXT("oc_m0"), TEXT("enabled Nanite on SM_Dev_NaniteSphere"));
		}
		OCEd::Save(Mesh);
		for (const bool bStress : { false, true })
		{
			const FString Path = bStress ? TEXT("/Game/Maps/Test/L_Stress") : TEXT("/Game/Maps/Test/L_PerfBaseline");
			NewOrClearLevel(Path);
			M0Environment();
			if (bStress)
			{
				M0Stress(Mesh);
			}
			SaveCurrentLevel(Path, TEXT("oc_m0"));
		}
		return true;
	}

	/** On-foot input actions, IMC_OnFoot / IMC_Aiming and DA_OCInputConfig (M1 movement, M6 fire). */
	UOCInputConfig* OnFootInput(const TCHAR* Tag)
	{
		const TPair<const TCHAR*, EInputActionValueType> Names[] = {
			{ TEXT("IA_Move"), EInputActionValueType::Axis2D }, { TEXT("IA_Look"), EInputActionValueType::Axis2D },
			{ TEXT("IA_Jump"), EInputActionValueType::Boolean }, { TEXT("IA_Sprint"), EInputActionValueType::Boolean },
			{ TEXT("IA_SprintToggle"), EInputActionValueType::Boolean }, { TEXT("IA_Crouch"), EInputActionValueType::Boolean },
			{ TEXT("IA_Aim"), EInputActionValueType::Boolean }, { TEXT("IA_SwapShoulder"), EInputActionValueType::Boolean },
			{ TEXT("IA_Interact"), EInputActionValueType::Boolean }, { TEXT("IA_Fire"), EInputActionValueType::Boolean } };
		TMap<FString, UInputAction*> A;
		for (const auto& N : Names)
		{
			A.Add(N.Key, Action(N.Key, InputDir, N.Value, Tag));
		}
		UInputMappingContext* OnFoot = Context(TEXT("IMC_OnFoot"), InputDir, [&A](UInputMappingContext* Imc) -> TArray<FRow>
		{
			return {
				// Move: X = right, Y = forward.
				{ A[TEXT("IA_Move")], TEXT("W"), { Swizzle(Imc) } },
				{ A[TEXT("IA_Move")], TEXT("S"), { Swizzle(Imc), Negate(Imc) } },
				{ A[TEXT("IA_Move")], TEXT("A"), { Negate(Imc) } },
				{ A[TEXT("IA_Move")], TEXT("D"), {} },
				{ A[TEXT("IA_Move")], TEXT("Gamepad_Left2D"), { DeadZone(Imc) } },
				// Look, X = yaw, Y = pitch. Same scheme as Epic's tested template: legacy controller scales ON
				// (DefaultInput.ini pins it; PlayerController yaw x2.5, pitch x-2.5), so Y is negated. Enhanced Input
				// reads raw mouse deltas, so the mouse needs no scalar. Stick is a rate: scaled by delta time, then
				// x2.5 by legacy = 150 deg/s yaw, 100 pitch.
				{ A[TEXT("IA_Look")], TEXT("Mouse2D"), { Negate(Imc, false, true, false) } },
				{ A[TEXT("IA_Look")], TEXT("Gamepad_Right2D"), { DeadZone(Imc), Negate(Imc, false, true, false), Scalar(Imc, 60.0, 40.0), ScaleByDt(Imc) } },
				{ A[TEXT("IA_Jump")], TEXT("SpaceBar"), {} },
				{ A[TEXT("IA_Jump")], TEXT("Gamepad_FaceButton_Bottom"), {} },
				{ A[TEXT("IA_Sprint")], TEXT("LeftShift"), {} },
				{ A[TEXT("IA_SprintToggle")], TEXT("Gamepad_LeftThumbstick"), {} },
				{ A[TEXT("IA_Crouch")], TEXT("C"), {} },
				{ A[TEXT("IA_Crouch")], TEXT("Gamepad_FaceButton_Right"), {} },
				{ A[TEXT("IA_Aim")], TEXT("RightMouseButton"), {} },
				{ A[TEXT("IA_Aim")], TEXT("Gamepad_LeftTrigger"), {}, { Down(Imc, 0.35f) } },
				{ A[TEXT("IA_Interact")], TEXT("F"), {} },
				{ A[TEXT("IA_Interact")], TEXT("Gamepad_FaceButton_Top"), {} },
				{ A[TEXT("IA_Fire")], TEXT("LeftMouseButton"), {} },
				{ A[TEXT("IA_Fire")], TEXT("Gamepad_RightTrigger"), {}, { Down(Imc, 0.35f) } } };
		}, Tag);
		UInputMappingContext* Aiming = Context(TEXT("IMC_Aiming"), InputDir, [&A](UInputMappingContext*) -> TArray<FRow>
		{
			return { { A[TEXT("IA_SwapShoulder")], TEXT("Q"), {} }, { A[TEXT("IA_SwapShoulder")], TEXT("Gamepad_RightThumbstick"), {} } };
		}, Tag);

		UOCInputConfig* Cfg = CastChecked<UOCInputConfig>(OCEd::GetOrCreateDataAsset(TEXT("DA_OCInputConfig"), InputDir, UOCInputConfig::StaticClass(), Tag));
		OCEd::SetProp(Cfg, TEXT("OnFootContext"), Ref(OnFoot));
		OCEd::SetProp(Cfg, TEXT("AimingContext"), Ref(Aiming));
		const TPair<const TCHAR*, const TCHAR*> Props[] = { { TEXT("Move"), TEXT("IA_Move") }, { TEXT("Look"), TEXT("IA_Look") }, { TEXT("Jump"), TEXT("IA_Jump") },
			{ TEXT("Sprint"), TEXT("IA_Sprint") }, { TEXT("SprintToggle"), TEXT("IA_SprintToggle") }, { TEXT("Crouch"), TEXT("IA_Crouch") },
			{ TEXT("Aim"), TEXT("IA_Aim") }, { TEXT("SwapShoulder"), TEXT("IA_SwapShoulder") }, { TEXT("Interact"), TEXT("IA_Interact") }, { TEXT("Fire"), TEXT("IA_Fire") } };
		for (const auto& P : Props)
		{
			OCEd::SetProp(Cfg, P.Key, Ref(A[P.Value]));
		}
		OCEd::Save(Cfg);
		return Cfg;
	}

	bool SetupM1()
	{
		const TCHAR* Tag = TEXT("oc_m1");
		UOCInputConfig* Cfg = OnFootInput(Tag);

		// Give ABP_Unarmed our C++ base so its graph can read crouch/aim/sprint state.
		UBlueprint* Abp = CastChecked<UBlueprint>(OCEd::Require(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed")));
		UClass* Target = UOCCharacterAnimInstance::StaticClass();
		UClass* Current = UBlueprintEditorLibrary::GetBlueprintParentClass(Abp);
		if (Current != Target)
		{
			UBlueprintEditorLibrary::ReparentBlueprint(Abp, Target);
			OCEd::Log(Tag, FString::Printf(TEXT("reparented ABP_Unarmed: %s -> %s"), *GetNameSafe(Current), *Target->GetName()));
		}
		FKismetEditorUtilities::CompileBlueprint(Abp);
		OCEd::Save(Abp);

		UBlueprint* Player = Blueprint(TEXT("BP_OCPlayerCharacter"), TEXT("/Game/Core/Player"), AOCCharacter::StaticClass(), Tag);
		OCEd::SetProp(Cdo(Player), TEXT("InputConfig"), Ref(Cfg));
		OCEd::SetProp(Cdo(Player), TEXT("BodyMesh"), TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple"));
		OCEd::SetProp(Cdo(Player), TEXT("BodyAnimClass"), Ref(Abp->GeneratedClass));
		OCEd::Save(Player);
		UBlueprint* Mode = Blueprint(TEXT("BP_OCGameMode"), TEXT("/Game/Core"), AOCGameMode::StaticClass(), Tag);
		OCEd::SetProp(Cdo(Mode), TEXT("DefaultPawnClass"), Ref(Player->GeneratedClass));
		OCEd::Save(Mode);

		// Movement and camera test course.
		const FString MapPath = TEXT("/Game/Maps/Dev/L_DevPlayground");
		NewOrClearLevel(MapPath);
		Daylight(TEXT("Lighting"));
		Block(TEXT("Floor"), FVector(0, 0, -50), FVector(10000, 10000, 100), FRotator::ZeroRotator, TEXT("Ground"));
		OCEd::Spawn(APlayerStart::StaticClass(), FVector(0, 0, 100), FRotator::ZeroRotator, TEXT("PlayerStart"));
		// Stairs: 10 steps of 20 cm rise, 35 cm run (character step height is 45 cm). Each step is a box from its
		// front edge to the top of the flight, so there are no gaps.
		for (int32 i = 0; i < 10; ++i)
		{
			const double Length = 35 * (10 - i), Height = 20 * (i + 1);
			Block(FString::Printf(TEXT("Step_%02d"), i), FVector(800 + i * 35 + Length / 2, -600, Height / 2), FVector(Length, 300, Height));
		}
		Block(TEXT("Ramp_20deg"), FVector(800, 0, 120), FVector(800, 300, 20), FRotator(-20, 0, 0));   // walkable limit is about 44.8
		Block(TEXT("Ramp_40deg"), FVector(800, 600, 220), FVector(800, 300, 20), FRotator(-40, 0, 0));
		// Crouch tunnel: 120 cm clearance; standing capsule is 192 cm, crouched 120 cm.
		Block(TEXT("Tunnel_Left"), FVector(-800, -175, 100), FVector(800, 50, 200));
		Block(TEXT("Tunnel_Right"), FVector(-800, 175, 100), FVector(800, 50, 200));
		Block(TEXT("Tunnel_Roof"), FVector(-800, 0, 175), FVector(800, 400, 30));
		// Jump test: boxes 50 / 100 / 150 cm tall, and a 300 cm gap between platforms.
		const int32 Heights[] = { 50, 100, 150 };
		for (int32 i = 0; i < 3; ++i)
		{
			Block(FString::Printf(TEXT("JumpBox_%dcm"), Heights[i]), FVector(0, 800 + i * 300, Heights[i] / 2.0), FVector(200, 200, Heights[i]));
		}
		Block(TEXT("Gap_PlatformA"), FVector(-800, 800, 100), FVector(400, 400, 200));
		Block(TEXT("Gap_PlatformB"), FVector(-800, 1500, 100), FVector(400, 400, 200));
		// Camera collision test: a corridor 200 cm wide (walls at y -1200 and -1450, 50 cm thick).
		Block(TEXT("Corridor_Left"), FVector(0, -1200, 200), FVector(1500, 50, 400));
		Block(TEXT("Corridor_Right"), FVector(0, -1450, 200), FVector(1500, 50, 400));
		SaveCurrentLevel(MapPath, Tag);
		return true;
	}

	bool SetupM2()
	{
		const TCHAR* Tag = TEXT("oc_m2");
		// ---- Vehicle input
		const TPair<const TCHAR*, EInputActionValueType> Names[] = {
			{ TEXT("IA_Throttle"), EInputActionValueType::Axis1D }, { TEXT("IA_Brake"), EInputActionValueType::Axis1D },
			{ TEXT("IA_Steer"), EInputActionValueType::Axis1D }, { TEXT("IA_Handbrake"), EInputActionValueType::Boolean },
			{ TEXT("IA_VehicleLook"), EInputActionValueType::Axis2D }, { TEXT("IA_ExitVehicle"), EInputActionValueType::Boolean },
			{ TEXT("IA_RadioNext"), EInputActionValueType::Boolean }, { TEXT("IA_RadioPrevious"), EInputActionValueType::Boolean },
			{ TEXT("IA_ResetVehicle"), EInputActionValueType::Boolean } };
		TMap<FString, UInputAction*> A;
		for (const auto& N : Names)
		{
			A.Add(N.Key, Action(N.Key, InputDir, N.Value, Tag));
		}
		UInputMappingContext* Imc = Context(TEXT("IMC_Vehicle"), InputDir, [&A](UInputMappingContext* C) -> TArray<FRow>
		{
			return {
				{ A[TEXT("IA_Throttle")], TEXT("W"), {} },
				{ A[TEXT("IA_Throttle")], TEXT("Gamepad_RightTriggerAxis"), {} },
				{ A[TEXT("IA_Brake")], TEXT("S"), {} },
				{ A[TEXT("IA_Brake")], TEXT("Gamepad_LeftTriggerAxis"), {} },
				{ A[TEXT("IA_Steer")], TEXT("A"), { Negate(C) } },
				{ A[TEXT("IA_Steer")], TEXT("D"), {} },
				{ A[TEXT("IA_Steer")], TEXT("Gamepad_LeftX"), { DeadZone(C, 0.15f, false) } },
				{ A[TEXT("IA_Handbrake")], TEXT("SpaceBar"), {} },
				{ A[TEXT("IA_Handbrake")], TEXT("Gamepad_RightShoulder"), {} },
				// Free look adds degrees to the camera directly (no controller scales here): mouse delta x 0.25 deg;
				// stick 150 deg/s yaw, 90 deg/s pitch.
				{ A[TEXT("IA_VehicleLook")], TEXT("Mouse2D"), { Scalar(C, 0.25, 0.25) } },
				{ A[TEXT("IA_VehicleLook")], TEXT("Gamepad_Right2D"), { DeadZone(C), Scalar(C, 150.0, 90.0), ScaleByDt(C) } },
				{ A[TEXT("IA_ExitVehicle")], TEXT("F"), {} },
				{ A[TEXT("IA_ExitVehicle")], TEXT("Gamepad_FaceButton_Top"), {} },
				{ A[TEXT("IA_RadioNext")], TEXT("E"), {} },
				{ A[TEXT("IA_RadioNext")], TEXT("Gamepad_DPad_Right"), {} },
				{ A[TEXT("IA_RadioPrevious")], TEXT("Q"), {} },
				{ A[TEXT("IA_RadioPrevious")], TEXT("Gamepad_DPad_Left"), {} },
				{ A[TEXT("IA_ResetVehicle")], TEXT("R"), {} },
				{ A[TEXT("IA_ResetVehicle")], TEXT("Gamepad_DPad_Down"), {} } };
		}, Tag);
		UOCVehicleInputConfig* Vin = CastChecked<UOCVehicleInputConfig>(OCEd::GetOrCreateDataAsset(TEXT("DA_OCVehicleInputConfig"), InputDir, UOCVehicleInputConfig::StaticClass(), Tag));
		Vin->Modify();
		Vin->VehicleContext = Imc;
		Vin->Throttle = A[TEXT("IA_Throttle")];
		Vin->Brake = A[TEXT("IA_Brake")];
		Vin->Steer = A[TEXT("IA_Steer")];
		Vin->Handbrake = A[TEXT("IA_Handbrake")];
		Vin->Look = A[TEXT("IA_VehicleLook")];
		Vin->Exit = A[TEXT("IA_ExitVehicle")];
		Vin->RadioNext = A[TEXT("IA_RadioNext")];
		Vin->RadioPrevious = A[TEXT("IA_RadioPrevious")];
		Vin->ResetVehicle = A[TEXT("IA_ResetVehicle")];
		OCEd::Save(Vin);

		// ---- Radio: original stations for Marevia (no real brands or music).
		struct FStation { const TCHAR* Asset; const TCHAR* Display; const TCHAR* Genre; float Length; };
		const FStation Stations[] = { { TEXT("DA_Radio_HarborBreeze"), TEXT("Harbor Breeze FM"), TEXT("Coastal pop"), 1500.0f },
			{ TEXT("DA_Radio_Underground"), TEXT("Marevia Underground"), TEXT("Electronic"), 1800.0f },
			{ TEXT("DA_Radio_OldTown"), TEXT("Old Town Classics"), TEXT("Classics"), 2100.0f } };
		TArray<TObjectPtr<UOCRadioStationData>> Radio;
		for (const FStation& S : Stations)
		{
			UOCRadioStationData* St = CastChecked<UOCRadioStationData>(OCEd::GetOrCreateDataAsset(S.Asset, FString(VehDir) / TEXT("Radio"), UOCRadioStationData::StaticClass(), Tag));
			St->Modify();
			St->DisplayName = FText::FromString(S.Display);
			St->Genre = FText::FromString(S.Genre);
			St->LengthSeconds = S.Length;
			OCEd::Save(St);
			Radio.Add(St);
		}
		USkeletalMesh* BikeMesh = ImportBikeChassis();

		// ---- Wheels. Springs carry the car about a third into its travel: rate (N/cm) ~ mass * g / 4 / (0.35 * raise).
		// 250 N/cm couldn't hold the 1400 kg coupe within 10 cm: it bottomed out and sat on its body.
		TPair<float, float> Rw = WheelSize(FString(VehDir) / TEXT("SportsCar/SM_SportsCar_Wheel"));
		OCEd::Log(Tag, FString::Printf(TEXT("coupe wheel radius %.1f cm, width %.1f cm"), Rw.Key, Rw.Value));
		FWheel Coupe; Coupe.Spring = 900.0f;
		UClass* CoupeF = MakeWheel(TEXT("BP_Wheel_Coupe_Front"), EAxleType::Front, Rw.Key, Rw.Value, 40.0f, false, false, Coupe);
		UClass* CoupeR = MakeWheel(TEXT("BP_Wheel_Coupe_Rear"), EAxleType::Rear, Rw.Key, Rw.Value, 0.0f, true, true, Coupe);
		Rw = WheelSize(FString(VehDir) / TEXT("OffroadCar/SM_Offroad_Tire"));
		OCEd::Log(Tag, FString::Printf(TEXT("offroad wheel radius %.1f cm, width %.1f cm"), Rw.Key, Rw.Value));
		FWheel Off; Off.Friction = 3.5f; Off.Spring = 650.0f; Off.Raise = 20.0f; Off.Drop = 20.0f;
		UClass* OffF = MakeWheel(TEXT("BP_Wheel_Offroad_Front"), EAxleType::Front, Rw.Key, Rw.Value, 35.0f, true, false, Off);
		UClass* OffR = MakeWheel(TEXT("BP_Wheel_Offroad_Rear"), EAxleType::Rear, Rw.Key, Rw.Value, 0.0f, true, true, Off);
		FWheel Bk; Bk.Friction = 3.0f; Bk.Spring = 120.0f; Bk.Raise = 8.0f; Bk.Drop = 8.0f; Bk.Brake = 600.0f;
		UClass* BikeF = MakeWheel(TEXT("BP_Wheel_Bike_Front"), EAxleType::Front, 32.0f, 12.0f, 30.0f, false, false, Bk);
		UClass* BikeR = MakeWheel(TEXT("BP_Wheel_Bike_Rear"), EAxleType::Rear, 32.0f, 12.0f, 0.0f, true, true, Bk);

		// ---- Vehicle data (only the listed fields; damage, steering and motorbike tuning stay as edited).
		UOCVehicleData* CoupeData = VehicleData(TEXT("DA_Vehicle_Coupe"), TEXT("Strada Coupe"));
		CoupeData->Mesh = CastChecked<USkeletalMesh>(OCEd::Require(FString(VehDir) / TEXT("SportsCar/SKM_SportsCar")));
		CoupeData->AnimClass = AnimClass(FString(VehDir) / TEXT("SportsCar/ABP_SportsCar"));
		CoupeData->VisualParts = { Part(MakeCoupeBody()->GetPathName()), Part(FString(VehDir) / TEXT("SportsCar/SM_SportsCar_Glass")) };
		CoupeData->VisualParts.Append(WheelParts(FString(VehDir) / TEXT("SportsCar/SM_SportsCar_Wheel"),
			{ TEXT("Phys_Wheel_FL"), TEXT("Phys_Wheel_FR"), TEXT("Phys_Wheel_BL"), TEXT("Phys_Wheel_BR") }, 0.0, -90.0));
		CoupeData->Mass = 1400.0f;
		CoupeData->DragCoefficient = 0.3f;
		CoupeData->ChassisWidth = 180.0f;
		CoupeData->ChassisHeight = 120.0f;
		// Linear paint colours a sports coupe on the Marevia coast might wear (M_Master_CarPaint).
		CoupeData->PaintColors = { FLinearColor(0.80f, 0.05f, 0.02f, 1.0f), FLinearColor(0.85f, 0.32f, 0.02f, 1.0f), FLinearColor(0.90f, 0.62f, 0.02f, 1.0f),
			FLinearColor(0.02f, 0.02f, 0.025f, 1.0f), FLinearColor(0.75f, 0.75f, 0.73f, 1.0f), FLinearColor(0.30f, 0.31f, 0.33f, 1.0f),
			FLinearColor(0.02f, 0.09f, 0.32f, 1.0f), FLinearColor(0.03f, 0.18f, 0.08f, 1.0f) };
		CoupeData->DirtRange = FVector2D(0.05, 0.4);
		CoupeData->WheelSetups = WheelSetups({ { CoupeF, TEXT("Phys_Wheel_FL") }, { CoupeF, TEXT("Phys_Wheel_FR") }, { CoupeR, TEXT("Phys_Wheel_BL") }, { CoupeR, TEXT("Phys_Wheel_BR") } });
		CoupeData->TorqueCurvePoints = Points({ { 0, 0.5 }, { 2500, 0.8 }, { 5000, 1.0 }, { 7000, 0.85 } });
		CoupeData->EngineSetup = Engine(650.0f, 7000.0f, 900.0f);
		CoupeData->TransmissionSetup = Transmission({ 4.0f, 2.6f, 1.8f, 1.4f, 1.1f, 0.9f }, 3.4f, 6200.0f, 3000.0f);
		CoupeData->DifferentialSetup = Differential(EVehicleDifferential::RearWheelDrive);
		CoupeData->SteeringCurvePoints = Points({ { 0, 1.0 }, { 60, 0.7 }, { 120, 0.45 }, { 200, 0.3 } });
		CoupeData->Camera = Camera(650.0f, 150.0f);
		CoupeData->RadioStations = Radio;
		OCEd::Save(CoupeData);

		UOCVehicleData* OffData = VehicleData(TEXT("DA_Vehicle_Offroad"), TEXT("Terra 4x4"));
		OffData->Mesh = CastChecked<USkeletalMesh>(OCEd::Require(FString(VehDir) / TEXT("OffroadCar/SKM_Offroad")));
		OffData->AnimClass = AnimClass(FString(VehDir) / TEXT("OffroadCar/Offroad_AnimBP"));
		OffData->VisualParts = { Part(FString(VehDir) / TEXT("OffroadCar/SM_Offroad_Body")) };
		OffData->VisualParts.Append(WheelParts(FString(VehDir) / TEXT("OffroadCar/SM_Offroad_Tire"), { TEXT("VisWheel_FL"), TEXT("VisWheel_FR"), TEXT("VisWheel_BL"), TEXT("VisWheel_BR") }));
		OffData->Mass = 2000.0f;
		OffData->DragCoefficient = 0.45f;
		OffData->ChassisWidth = 200.0f;
		OffData->ChassisHeight = 170.0f;
		OffData->WheelSetups = WheelSetups({ { OffF, TEXT("PhysWheel_FL") }, { OffF, TEXT("PhysWheel_FR") }, { OffR, TEXT("PhysWheel_BL") }, { OffR, TEXT("PhysWheel_BR") } });
		OffData->TorqueCurvePoints = Points({ { 0, 0.7 }, { 1500, 1.0 }, { 3500, 0.95 }, { 5500, 0.7 } });
		OffData->EngineSetup = Engine(800.0f, 5500.0f, 800.0f);
		OffData->TransmissionSetup = Transmission({ 4.5f, 2.9f, 1.9f, 1.3f, 1.0f }, 3.9f, 4800.0f, 2200.0f);
		OffData->DifferentialSetup = Differential(EVehicleDifferential::AllWheelDrive, 0.5f);
		OffData->SteeringCurvePoints = Points({ { 0, 1.0 }, { 50, 0.7 }, { 100, 0.45 }, { 160, 0.3 } });
		OffData->Camera = Camera(750.0f, 200.0f, 85.0f, 96.0f, 140.0f);
		OffData->RadioStations = Radio;
		OCEd::Save(OffData);

		UOCVehicleData* BikeData = VehicleData(TEXT("DA_Vehicle_Bike"), TEXT("Marevia Scrambler"));
		BikeData->Mesh = BikeMesh;
		BikeData->Mass = 230.0f;
		BikeData->DragCoefficient = 0.6f;
		BikeData->ChassisWidth = 40.0f;
		BikeData->ChassisHeight = 110.0f;
		BikeData->bOverrideCenterOfMass = true;
		BikeData->CenterOfMassOffset = FVector(0.0, 0.0, -25.0);
		BikeData->WheelSetups = WheelSetups({ { BikeF, TEXT("PhysWheel_FL") }, { BikeF, TEXT("PhysWheel_FR") }, { BikeR, TEXT("PhysWheel_RL") }, { BikeR, TEXT("PhysWheel_RR") } });
		BikeData->TorqueCurvePoints = Points({ { 0, 0.6 }, { 4000, 0.9 }, { 8000, 1.0 }, { 10000, 0.8 } });
		BikeData->EngineSetup = Engine(140.0f, 10000.0f, 1400.0f);
		BikeData->TransmissionSetup = Transmission({ 3.2f, 2.2f, 1.7f, 1.35f, 1.1f }, 3.0f, 9000.0f, 5000.0f);
		BikeData->DifferentialSetup = Differential(EVehicleDifferential::RearWheelDrive);
		BikeData->SteeringCurvePoints = Points({ { 0, 1.0 }, { 20, 0.6 }, { 40, 0.35 }, { 80, 0.2 }, { 140, 0.12 } });
		BikeData->Camera = Camera(450.0f, 110.0f, 85.0f, 104.0f, 150.0f);
		BikeData->DriverOffset = FVector(0.0, 0.0, 100.0);
		BikeData->ExitOffsets = { FVector(0, -110, 60), FVector(0, 110, 60), FVector(-200, 0, 60) };
		BikeData->MaxExitSpeedKmh = 20.0f;
		BikeData->RadioStations.Reset();
		OCEd::Save(BikeData);

		// ---- Blueprints
		TArray<TPair<FString, UOCVehicleData*>> Datas = { { TEXT("BP_OCVehicle_Coupe"), CoupeData }, { TEXT("BP_OCVehicle_Offroad"), OffData },
			{ TEXT("BP_OCVehicle_Bike"), BikeData } };
		for (const TPair<FString, UOCVehicleData*>& D : Datas)
		{
			const bool bBike = D.Key == TEXT("BP_OCVehicle_Bike");
			UBlueprint* Bp = Blueprint(D.Key, FString(VehDir) / TEXT("Blueprints"), bBike ? AOCMotorbike::StaticClass() : AOCVehicle::StaticClass(), Tag);
			OCEd::SetProp(Cdo(Bp), TEXT("VehicleData"), Ref(D.Value));
			OCEd::SetProp(Cdo(Bp), TEXT("InputConfig"), Ref(Vin));
			if (bBike)
			{
				OCEd::SetProp(Cdo(Bp), TEXT("BodyMesh"), TEXT("/Engine/BasicShapes/Cube.Cube"));
				OCEd::SetProp(Cdo(Bp), TEXT("WheelMesh"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
			}
			OCEd::Save(Bp);
		}
		BuildDrivingMap(Datas);
		return true;
	}

	// ---- M6 ------------------------------------------------------------------------------------

	/** Fire input, the pistol, and the player's starting weapon. */
	bool SetupM6()
	{
		const TCHAR* Tag = TEXT("oc_m6");
		OnFootInput(Tag);

		UOCWeaponData* Pistol = CastChecked<UOCWeaponData>(OCEd::GetOrCreateDataAsset(TEXT("DA_Weapon_Pistol"), TEXT("/Game/Weapons"), UOCWeaponData::StaticClass(), Tag));
		Pistol->Modify();
		Pistol->DisplayName = FText::FromString(TEXT("Pistola"));
		Pistol->DamageType = EOCWeaponDamageType::Bullet;
		Pistol->Damage = 34.f;            // three hits put a pedestrian (100) down
		Pistol->HitImpulse = 300.f;
		Pistol->FireRate = 4.f;
		Pistol->bAutomatic = false;
		Pistol->bHitscan = true;
		Pistol->ProjectileClass = AOCProjectile::StaticClass(); // tracer only
		Pistol->ProjectileSpeed = 30000.f;
		Pistol->GunshotSeverity = 0.5f;
		Pistol->AmmoPerShot = 1;
		Pistol->Range = 6000.f;
		Pistol->MagazineSize = 12;
		Pistol->StartingReserve = 48;
		Pistol->MaxReserve = 120;
		Pistol->ReloadSeconds = 1.6f;
		OCEd::Save(Pistol);

		// The player starts with the pistol: set it on the Weapon component template of the player Blueprint.
		UBlueprint* Player = CastChecked<UBlueprint>(OCEd::Require(TEXT("/Game/Core/Player/BP_OCPlayerCharacter")));
		FKismetEditorUtilities::CompileBlueprint(Player);
		UOCWeaponComponent* Weapon = FindObject<UOCWeaponComponent>(Cdo(Player), TEXT("Weapon"));
		if (!Weapon)
		{
			UE_LOG(LogOpenCity, Error, TEXT("oc_m6: BP_OCPlayerCharacter has no Weapon component"));
			return false;
		}
		Weapon->Modify();
		OCEd::SetProp(Weapon, TEXT("DefaultWeapon"), Ref(Pistol));
		Player->MarkPackageDirty();
		OCEd::Save(Player);
		OCEd::Log(Tag, TEXT("IA_Fire mapped, DA_Weapon_Pistol on BP_OCPlayerCharacter"));
		return true;
	}

	// ---- M8 ------------------------------------------------------------------------------------

	/** Layout metres (x east, y north, height above sea) to world centimetres. */
	FVector LayoutCm(double X, double Y, double Z)
	{
		return FVector(X * 100.0, -Y * 100.0, Z * 100.0);
	}

	FGameplayTag Tag(const TCHAR* Name)
	{
		return Name && *Name ? FGameplayTag::RequestGameplayTag(FName(Name)) : FGameplayTag();
	}

	FOCDialogueLine Line(const TCHAR* Speaker, const TCHAR* Text, float Seconds = 4.5f, const TCHAR* OnlyIf = nullptr)
	{
		FOCDialogueLine L;
		L.Speaker = FText::FromString(Speaker);
		L.Text = FText::FromString(Text);
		L.Seconds = Seconds;
		L.OnlyIf = Tag(OnlyIf);
		return L;
	}

	FOCMissionCharacter Person(const TCHAR* Name, EOCFaction Faction, const FVector& At, bool bFemale, bool bFollow, bool bMustSurvive)
	{
		FOCMissionCharacter C;
		C.Name = Name;
		C.Faction = Faction;
		C.Location = At;
		C.bFemale = bFemale;
		C.bFollowPlayer = bFollow;
		C.bMustSurvive = bMustSurvive;
		return C;
	}

	/** Builds one mission asset: objectives are made with the mission as their outer (instanced). */
	struct FMissionBuilder
	{
		UOCMissionData* M = nullptr;
		TArray<UOCObjective*> Objs;

		FMissionBuilder(int32 Index, const TCHAR* Asset, const TCHAR* Display, const TCHAR* Chapter, const TCHAR* Desc, const TCHAR* Tag)
		{
			M = CastChecked<UOCMissionData>(OCEd::GetOrCreateDataAsset(FString(TEXT("DA_Mission_")) + Asset, TEXT("/Game/Missions"), UOCMissionData::StaticClass(), Tag));
			M->Modify();
			// Retire the previous run's objectives so they are not saved again.
			for (FOCMissionObjective& Old : M->Objectives)
			{
				if (Old.Objective)
				{
					Old.Objective->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
					Old.Objective->MarkAsGarbage();
				}
			}
			M->Objectives.Reset();
			M->StoryIndex = Index;
			M->DisplayName = FText::FromString(Display);
			M->Chapter = FText::FromString(Chapter);
			M->Description = FText::FromString(Desc);
			M->IntroLines.Reset();
			M->OutroLines.Reset();
			M->ExtraMilestones.Reset();
			M->StartMilestones.Reset();
			M->UnlocksAreas.Reset();
			M->CheckpointObjectiveIndex = 0;
		}

		template <typename T>
		T* Add(const TCHAR* Text)
		{
			T* O = NewObject<T>(M, NAME_None, RF_Public | RF_Transactional);
			O->Description = FText::FromString(Text);
			Objs.Add(O);
			return O;
		}

		UOCObjectiveReach* Reach(const TCHAR* Text, const FVector& At, float RadiusCm = 2000.f)
		{
			UOCObjectiveReach* R = Add<UOCObjectiveReach>(Text);
			R->Location = At;
			R->RadiusCm = RadiusCm;
			return R;
		}

		UOCObjectiveEliminate* Fight(const TCHAR* Text, const FVector& At, int32 Count, int32 Waves = 1, const TCHAR* Who = TEXT("Salvi's men"))
		{
			UOCObjectiveEliminate* E = Add<UOCObjectiveEliminate>(Text);
			E->HostileCount = Count;
			E->HostileWaves = Waves;
			E->HostileSpawnAt = At;
			E->HostileSpawnRadiusCm = 2200.f;
			E->HostileName = Who;
			return E;
		}

		UOCObjectiveSurvive* Hold(const TCHAR* Text, const FVector& At, float Seconds, int32 Count = 0, int32 Waves = 1, float StayWithinCm = 0.f)
		{
			UOCObjectiveSurvive* S = Add<UOCObjectiveSurvive>(Text);
			S->DurationSeconds = Seconds;
			S->Location = At;
			S->StayWithinCm = StayWithinCm;
			S->HostileCount = Count;
			S->HostileWaves = Waves;
			S->HostileSpawnAt = At;
			S->HostileSpawnRadiusCm = 2500.f;
			return S;
		}

		void Finish(const FVector& Start, const TCHAR* Requires, const TCHAR* Completes, int32 Reward, int32 Checkpoint, const TCHAR* Area = nullptr)
		{
			M->StartLocation = Start;
			M->StartRadiusCm = 500.f;
			M->RequiredMilestone = Tag(Requires);
			M->CompletesMilestone = Tag(Completes);
			M->Reward = Reward;
			M->CheckpointObjectiveIndex = FMath::Clamp(Checkpoint, 0, FMath::Max(0, Objs.Num() - 1));
			if (Area)
			{
				M->UnlocksAreas.Add(Tag(Area));
			}
			for (UOCObjective* O : Objs)
			{
				FOCMissionObjective Entry;
				Entry.Objective = O;
				Entry.bRequired = true;
				M->Objectives.Add(Entry);
			}
			OCEd::Save(M);
		}
	};

	/**
	 * The 20-mission campaign of STORY.md, at its places in the layout, in story order: each mission is
	 * offered once the previous one is done. Stand-ins where the world has no interior or set piece yet:
	 * interiors are reached at the door, the ferry and the train are places, not rides; Il Faro meets at
	 * the ferry pier (the breakwater is behind the swing bridge until mission 10).
	 */
	bool SetupM8()
	{
		const TCHAR* T = TEXT("oc_m8");
		const TCHAR* Prologue = TEXT("Prologue: The Key");
		const TCHAR* Act1 = TEXT("Act 1: Coming Home");
		const TCHAR* Act2 = TEXT("Act 2: The Port");
		const TCHAR* Act3 = TEXT("Act 3: Family");
		const TCHAR* Ending = TEXT("Ending");
		const TCHAR* Epilogue = TEXT("Epilogue");

		// Places (layout metres -> world cm). Streets next to the landmarks, for markers and arrivals.
		const FVector SantaLucia = LayoutCm(730.6, 1209.8, 46.99);
		const FVector Townhouse = LayoutCm(555.7, 1158.0, 32.39);
		const FVector Hospital = LayoutCm(450.5, 1520.4, 16.47);
		const FVector FishMarket = LayoutCm(581.0, 365.4, 5.65);
		const FVector LockUp = LayoutCm(1440.1, 554.3, 8.19);
		const FVector FerryPier = LayoutCm(1354.2, 274.3, 5.3);
		const FVector BridgeControl = LayoutCm(840.0, 260.0, 5.36);
		const FVector Terminal = LayoutCm(730.0, -95.0, 2.5);
		const FVector Garage = LayoutCm(2135.9, 1160.2, 11.42);
		const FVector Kiln = LayoutCm(2629.8, 1538.4, 11.66);
		const FVector Stazione = LayoutCm(2261.4, 946.5, 12.06);
		const FVector Medusa = LayoutCm(2213.3, 230.4, 4.65);
		const FVector Riviera = LayoutCm(2642.0, 285.5, 4.08);
		const FVector Villa = LayoutCm(630.0, 1960.0, 69.59);
		const FVector LookoutRoad = LayoutCm(450.0, 1850.0, 49.13);
		const FVector Lookout = LayoutCm(375.0, 2030.0, 98.55);
		const FVector Cava = LayoutCm(2550.0, 2380.0, 288.23);
		const FVector Diga = LayoutCm(1695.0, 2455.0, 357.84);
		const FVector Eremo = LayoutCm(774.3, 2645.7, 471.77);
		const FVector CoastCut = LayoutCm(188.6, 1568.2, 13.78);
		const FVector Ahead(800.0, 0.0, 0.0);
		TArray<UOCMissionData*> All;

		// 1 ---- Funerale
		{
			FMissionBuilder B(1, TEXT("Funerale"), TEXT("Funerale"), Prologue,
				TEXT("Drive Beppe home from the cemetery with a Salvi car behind you; lose it in the old town without drawing police attention."), T);
			B.M->IntroLines = { Line(TEXT("Beppe"), TEXT("Your father would have hated the flowers. Here. The key to the townhouse. He wanted you to have it.")),
				Line(TEXT("Beppe"), TEXT("Don't look now. The grey car by the gate. Salvi's. They've followed us since the church.")),
				Line(TEXT("Beppe"), TEXT("Take my car. Lose them in the old town, and for God's sake don't bring the police into it.")) };
			UOCObjectiveEscape* Lose = B.Add<UOCObjectiveEscape>(TEXT("Lose the Salvi car in the old town"));
			Lose->PlayerVehicle = TEXT("Coupe");
			Lose->FailAtHeatLevel = 1;
			Lose->PursuerSpeedKmh = 70.f;
			UOCObjectiveReach* Home = B.Reach(TEXT("Drive Beppe home to the garage in Le Fornaci"), Garage, 2000.f);
			Home->FailAtHeatLevel = 1;
			Home->Lines = { Line(TEXT("Beppe"), TEXT("Good. Now home, over the Ponte San Rocco. Gently.")) };
			B.M->OutroLines = { Line(TEXT("Beppe"), TEXT("The port's still taped off from the fire. Tomorrow they open it. Go and look, if you can stand to.")) };
			B.Finish(SantaLucia + Ahead, nullptr, TEXT("Story.Mission.Funerale"), 500, 0, TEXT("Area.PortoVecchio"));
			All.Add(B.M);
		}
		// 2 ---- La Casa Chiusa
		{
			FMissionBuilder B(2, TEXT("LaCasaChiusa"), TEXT("La Casa Chiusa"), Act1,
				TEXT("Re-open the sealed townhouse at night; find Matteo's ledger before Salvi's men do."), T);
			UOCObjectiveReach* In = B.Reach(TEXT("Get into the sealed townhouse, on foot"), Townhouse, 1200.f);
			In->bOnFoot = true;
			In->SetHourOnStart = 22.5f;
			In->Lines = { Line(TEXT("Aurelio"), TEXT("Twelve years since I used this key.")) };
			UOCObjectiveEliminate* Men = B.Fight(TEXT("Salvi's men want the ledger too: stop them"), Townhouse, 4);
			Men->Lines = { Line(TEXT("Aurelio"), TEXT("Matteo's ledger. And headlights outside. Of course.")) };
			B.Reach(TEXT("Take the ledger to Beppe's garage"), Garage, 2000.f);
			B.M->OutroLines = { Line(TEXT("Beppe"), TEXT("Your brother wrote everything down. Payments, names. And a nurse at San Martino: Nina.")) };
			B.Finish(Townhouse + Ahead, TEXT("Story.Mission.Funerale"), TEXT("Story.Mission.LaCasaChiusa"), 800, 1);
			All.Add(B.M);
		}
		// 3 ---- San Martino
		{
			FMissionBuilder B(3, TEXT("SanMartino"), TEXT("San Martino"), Act1,
				TEXT("Find Nina at the hospital under a false name; get her out past Salvi's watchers."), T);
			UOCObjectiveReach* Ward = B.Reach(TEXT("Find Nina at Ospedale San Martino"), Hospital, 1500.f);
			Ward->bOnFoot = true;
			UOCObjectiveReach* Out = B.Reach(TEXT("Walk Nina out to the townhouse; Salvi has men watching"), Townhouse, 1500.f);
			Out->bBringAllies = true;
			Out->Characters = { Person(TEXT("Nina"), EOCFaction::Ally, FVector::ZeroVector, true, true, true) };
			Out->HostileCount = 3;
			Out->HostileSpawnAt = Hospital;
			Out->HostileSpawnRadiusCm = 3500.f;
			Out->Lines = { Line(TEXT("Nina"), TEXT("Aurelio? They told me you were dead. Or in Genoa. Same thing.")),
				Line(TEXT("Nina"), TEXT("Two men in the car park. They've sat there for a week. Stay close.")) };
			B.M->OutroLines = { Line(TEXT("Nina"), TEXT("The fire wasn't an accident. Matteo knew they'd come. Ask at the fish market who bought the petrol.")) };
			B.Finish(Hospital + Ahead, TEXT("Story.Mission.LaCasaChiusa"), TEXT("Story.Mission.SanMartino"), 800, 1);
			All.Add(B.M);
		}
		// 4 ---- Il Mercato
		{
			FMissionBuilder B(4, TEXT("IlMercato"), TEXT("Il Mercato"), Act1,
				TEXT("Ask the right questions at the fish market, then tail a delivery van to the arson crew's lock-up without being seen."), T);
			UOCObjectiveReach* Ask = B.Reach(TEXT("Ask around the fish market"), FishMarket, 1500.f);
			Ask->bOnFoot = true;
			UOCObjectiveChase* Van = B.Add<UOCObjectiveChase>(TEXT("Follow the van to the lock-up; don't get close"));
			Van->bTail = true;
			Van->TargetStart = FishMarket + FVector(2500.0, 0.0, 0.0);
			Van->TargetEnd = LockUp;
			Van->TargetSpeedKmh = 50.f;
			Van->VehicleName = TEXT("Offroad");
			Van->PlayerVehicle = TEXT("Coupe");
			Van->Lines = { Line(TEXT("Fishmonger"), TEXT("Petrol? Rocco Lanza's boys bought jerrycans. That's their van, loading now.")) };
			B.Fight(TEXT("Take the lock-up from Rocco's crew"), LockUp, 4, 1, TEXT("Rocco's crew"));
			B.M->OutroLines = { Line(TEXT("Aurelio"), TEXT("Receipts from the Salvi terminal. A driver signed for the cans. He'll run to his boss.")) };
			B.Finish(FishMarket + Ahead, TEXT("Story.Mission.SanMartino"), TEXT("Story.Mission.IlMercato"), 1000, 1);
			All.Add(B.M);
		}
		// 5 ---- Strada Costiera
		{
			FMissionBuilder B(5, TEXT("StradaCostiera"), TEXT("Strada Costiera"), Act1,
				TEXT("Chase a terminal driver who saw the arsonists, before he reaches Villa Salvi."), T);
			UOCObjectiveChase* Chase = B.Add<UOCObjectiveChase>(TEXT("Stop the driver before the Colline checkpoint"));
			Chase->TargetStart = FishMarket + FVector(3000.0, 0.0, 0.0);
			Chase->TargetEnd = CoastCut;
			Chase->TargetSpeedKmh = 85.f;
			Chase->PlayerVehicle = TEXT("Coupe");
			Chase->Lines = { Line(TEXT("Nina"), TEXT("That's him, the terminal driver. If he reaches the hills, Salvi's people will hide him for good.")) };
			B.M->OutroLines = { Line(TEXT("Driver"), TEXT("All right! Rocco Lanza's crew set it. They keep the guns at the old kiln in Le Fornaci.")),
				Line(TEXT("Aurelio"), TEXT("And the checkpoint on the hill road just waved us through. Salvi's friends are nervous.")) };
			B.Finish(FishMarket + Ahead * 2.0, TEXT("Story.Mission.IlMercato"), TEXT("Story.Mission.StradaCostiera"), 1500, 0, TEXT("Area.LeColline"));
			All.Add(B.M);
		}
		// 6 ---- La Cava
		{
			FMissionBuilder B(6, TEXT("LaCava"), TEXT("La Cava"), Act1,
				TEXT("The accelerant came from the quarry. Drive the pass road up to it and survive the ambush waiting there."), T);
			B.M->StartMilestones = { Tag(TEXT("Story.Mission.LaCava")) }; // the pass road opens for this mission
			B.Reach(TEXT("Drive the pass road up to the quarry"), Cava, 3000.f)->Lines = {
				Line(TEXT("Beppe"), TEXT("The barrier on the pass road is gone. Somebody wants you up there. Careful.")) };
			UOCObjectiveSurvive* Ambush = B.Hold(TEXT("Survive the ambush"), Cava, 45.f, 4, 3);
			Ambush->HostileName = TEXT("Quarry men");
			B.M->OutroLines = { Line(TEXT("Aurelio"), TEXT("Industrial accelerant, signed out to Rocco Lanza. He's holed up at the kiln.")) };
			B.Finish(LayoutCm(1935.0, 1896.0, 57.0), // the foot of the pass road, by the Ferrale barrier
				 TEXT("Story.Mission.StradaCostiera"), TEXT("Story.Mission.LaCava.Done"), 2000, 1, TEXT("Area.MonteFerrale"));
			All.Add(B.M);
		}
		// 7 ---- La Fornace
		{
			FMissionBuilder B(7, TEXT("LaFornace"), TEXT("La Fornace"), Act1,
				TEXT("Fight through Rocco's crew in the abandoned kiln. Rocco names Salvi and is shot by a sniper."), T);
			B.Reach(TEXT("Go to the abandoned kiln"), Kiln, 3000.f);
			B.Fight(TEXT("Fight through Rocco's crew"), Kiln, 4, 2, TEXT("Rocco's crew"));
			UOCObjectiveReach* Rocco = B.Reach(TEXT("Corner Rocco"), Kiln + FVector(800.0, 0.0, 0.0), 400.f);
			Rocco->Characters = { Person(TEXT("Rocco"), EOCFaction::Civilian, Kiln + FVector(800.0, 0.0, 0.0), false, false, false) };
			B.M->OutroLines = { Line(TEXT("Rocco"), TEXT("It was a job! Salvi paid. Salvi said after closing, nobody inside, he swore it...")),
				Line(TEXT("Aurelio"), TEXT("Rocco? ...A rifle, from the chimney line. Somebody didn't want him finishing that sentence."), 5.f),
				Line(TEXT("Mancuso"), TEXT("Commissario Mancuso. Walk with me, Castrovanni. The lifting bridge is down for you now. Don't make me regret it."), 6.f) };
			B.Finish(Garage + FVector(0.0, -2000.0, 0.0), TEXT("Story.Mission.LaCava.Done"), TEXT("Story.Mission.LaFornace"), 3000, 1, TEXT("Area.Lungomare"));
			All.Add(B.M);
		}
		// 8 ---- Notte al Medusa
		{
			FMissionBuilder B(8, TEXT("NotteAlMedusa"), TEXT("Notte al Medusa"), Act2,
				TEXT("A night at Club Medusa: get to the office, copy the books, walk out calmly."), T);
			UOCObjectiveReach* Door = B.Reach(TEXT("Walk into Club Medusa"), Medusa, 1200.f);
			Door->bOnFoot = true;
			Door->SetHourOnStart = 23.f;
			Door->FailAtHeatLevel = 1;
			UOCObjectiveSurvive* Copy = B.Hold(TEXT("Copy the books in the office; stay calm"), Medusa, 25.f, 0, 1, 2000.f);
			Copy->FailAtHeatLevel = 1;
			Copy->Lines = { Line(TEXT("Aurelio"), TEXT("Cash in, cash out, all of it through the terminal. Salvi launders the port through his own club.")) };
			UOCObjectiveReach* Out = B.Reach(TEXT("Walk out and get the copies to Beppe"), Garage, 2000.f);
			Out->FailAtHeatLevel = 1;
			B.M->OutroLines = { Line(TEXT("Mancuso"), TEXT("Nice work. Meet me at the ferry pier. Alone, Castrovanni.")) };
			B.Finish(Medusa + Ahead, TEXT("Story.Mission.LaFornace"), TEXT("Story.Mission.NotteAlMedusa"), 3000, 1);
			All.Add(B.M);
		}
		// 9 ---- Il Faro
		{
			FMissionBuilder B(9, TEXT("IlFaro"), TEXT("Il Faro"), Act2,
				TEXT("Meet Mancuso at the pier. Someone tipped off Salvi; hold out until she gets you both out."), T);
			UOCObjectiveReach* Meet = B.Reach(TEXT("Meet Mancuso at the ferry pier"), FerryPier, 1500.f);
			Meet->Characters = { Person(TEXT("Mancuso"), EOCFaction::Ally, FerryPier + FVector(300.0, 200.0, 0.0), true, false, true) };
			UOCObjectiveSurvive* Hold = B.Hold(TEXT("Hold the pier until Mancuso's people arrive; keep her alive"), FerryPier, 60.f, 4, 3, 4000.f);
			Hold->Lines = { Line(TEXT("Mancuso"), TEXT("Someone in my own office sold us. Get down!")) };
			B.M->OutroLines = { Line(TEXT("Mancuso"), TEXT("Salvi's pier is behind the swing bridge. Turn it, and I never heard about it.")) };
			B.Finish(FerryPier + Ahead, TEXT("Story.Mission.NotteAlMedusa"), TEXT("Story.Mission.IlFaro"), 2500, 1);
			All.Add(B.M);
		}
		// 10 ---- Ponte Girevole
		{
			FMissionBuilder B(10, TEXT("PonteGirevole"), TEXT("Ponte Girevole"), Act2,
				TEXT("Take the swing bridge control house and turn the bridge, to get onto Salvi's pier."), T);
			B.Reach(TEXT("Go to the swing bridge control house"), BridgeControl, 2000.f);
			B.Fight(TEXT("Clear Salvi's guards from the control house"), BridgeControl, 5);
			B.Hold(TEXT("Hold the control house while the bridge turns"), BridgeControl, 20.f, 3, 1, 3000.f);
			B.M->ExtraMilestones = { Tag(TEXT("Story.Act2.Start")) };
			B.M->OutroLines = { Line(TEXT("Beppe"), TEXT("The bridge is open. Every boat in the port saw you do it. Now Salvi knows it's war.")) };
			B.Finish(BridgeControl + FVector(0.0, -2500.0, 0.0), TEXT("Story.Mission.IlFaro"), TEXT("Story.Mission.PonteGirevole"), 3000, 1, TEXT("Area.MoloSalvi"));
			All.Add(B.M);
		}
		// 11 ---- Container 47
		{
			FMissionBuilder B(11, TEXT("Container47"), TEXT("Container 47"), Act2,
				TEXT("Find what Salvi really ships, then drive the evidence out with the port locked down."), T);
			B.Reach(TEXT("Get into the Salvi terminal"), Terminal, 2500.f);
			B.Fight(TEXT("Deal with the terminal guards and open container 47"), Terminal, 5);
			UOCObjectiveReach* Out = B.Reach(TEXT("Drive the evidence out to Beppe's garage; the port is locked down"), Garage, 2000.f);
			Out->SetHeatOnStart = 3;
			Out->PlayerVehicle = TEXT("Offroad");
			Out->Lines = { Line(TEXT("Aurelio"), TEXT("Weapons, crated as olive oil, bound for Isola Ventura. And there go the sirens.")) };
			B.Finish(Terminal + FVector(0.0, -2500.0, 0.0), TEXT("Story.Mission.PonteGirevole"), TEXT("Story.Mission.Container47"), 4000, 2);
			All.Add(B.M);
		}
		// 12 ---- La Diga
		{
			FMissionBuilder B(12, TEXT("LaDiga"), TEXT("La Diga"), Act2,
				TEXT("Salvi's men are dumping records in the reservoir. Catch them on the hairpins before they reach the dam."), T);
			UOCObjectiveChase* Chase = B.Add<UOCObjectiveChase>(TEXT("Catch the records car before the dam"));
			Chase->TargetStart = Cava + FVector(3000.0, 0.0, 0.0);
			Chase->TargetEnd = Diga;
			Chase->TargetSpeedKmh = 70.f;
			Chase->VehicleName = TEXT("Offroad");
			Chase->PlayerVehicle = TEXT("Coupe");
			B.M->OutroLines = { Line(TEXT("Aurelio"), TEXT("Ledgers from city hall. Salvi's friends, every one of them, and one name I know: Consorzio Levante.")) };
			B.Finish(Cava + Ahead, TEXT("Story.Mission.Container47"), TEXT("Story.Mission.LaDiga"), 3500, 0);
			All.Add(B.M);
		}
		// 13 ---- Fuoco al Garage
		{
			FMissionBuilder B(13, TEXT("FuocoAlGarage"), TEXT("Fuoco al Garage"), Act2,
				TEXT("Salvi hits back at Beppe's garage. Hold it, and get Beppe out alive."), T);
			UOCObjectiveReach* Go = B.Reach(TEXT("Get to Beppe's garage; Salvi's men are on the way"), Garage, 2000.f);
			Go->Lines = { Line(TEXT("Beppe"), TEXT("Aurelio! Cars outside, four of them. They've got cans. They mean to burn us like they burned Matteo.")) };
			UOCObjectiveSurvive* Hold = B.Hold(TEXT("Hold the garage and keep Beppe alive"), Garage, 75.f, 4, 4, 3500.f);
			Hold->Characters = { Person(TEXT("Beppe"), EOCFaction::Ally, Garage + FVector(200.0, 200.0, 0.0), false, false, true) };
			B.M->OutroLines = { Line(TEXT("Beppe"), TEXT("Salvi's at his villa in the hills. Finish it, but come back. I can't bury both of you.")) };
			B.Finish(Garage + FVector(0.0, -2500.0, 0.0), TEXT("Story.Mission.LaDiga"), TEXT("Story.Mission.FuocoAlGarage"), 3000, 1);
			All.Add(B.M);
		}
		// 14 ---- Villa Salvi
		{
			FMissionBuilder B(14, TEXT("VillaSalvi"), TEXT("Villa Salvi"), Act2,
				TEXT("Corner Salvi in his villa. He swears he ordered a fire after closing, and that someone else changed the time."), T);
			B.Reach(TEXT("Drive up to Villa Salvi"), Villa, 2500.f);
			B.Fight(TEXT("Get past Salvi's guards"), Villa, 5, 2);
			UOCObjectiveReach* Talk = B.Reach(TEXT("Corner Salvi"), Villa + FVector(600.0, 0.0, 0.0), 400.f);
			Talk->Characters = { Person(TEXT("Salvi"), EOCFaction::Civilian, Villa + FVector(600.0, 0.0, 0.0), false, false, false) };
			B.M->OutroLines = { Line(TEXT("Salvi"), TEXT("A warning! After closing, nobody inside. That was the order. Someone moved the time. Someone locked the door.")),
				Line(TEXT("Salvi"), TEXT("Ask your cousin who paid Rocco twice. Ask Dario about the Hotel Riviera."), 5.f) };
			B.Finish(Villa + FVector(0.0, 3000.0, 0.0), TEXT("Story.Mission.FuocoAlGarage"), TEXT("Story.Mission.VillaSalvi"), 5000, 1);
			All.Add(B.M);
		}
		// 15 ---- Hotel Riviera
		{
			FMissionBuilder B(15, TEXT("HotelRiviera"), TEXT("Hotel Riviera"), Act3,
				TEXT("Follow the money to Dario's office; read what he signed with Consorzio Levante."), T);
			UOCObjectiveReach* In = B.Reach(TEXT("Slip into the Hotel Riviera; no trouble"), Riviera, 1200.f);
			In->bOnFoot = true;
			In->SetHourOnStart = 1.f;
			In->FailAtHeatLevel = 1;
			UOCObjectiveSurvive* Read = B.Hold(TEXT("Read Dario's papers in his office"), Riviera, 20.f, 0, 1, 2000.f);
			Read->FailAtHeatLevel = 1;
			Read->Lines = { Line(TEXT("Aurelio"), TEXT("A hotel on Matteo's land, with the Hill families. Matteo's signature crossed out. Dated the week before the fire.")) };
			UOCObjectiveReach* Out = B.Reach(TEXT("Get back to the townhouse unseen"), Townhouse, 1500.f);
			Out->FailAtHeatLevel = 1;
			B.Finish(Riviera + Ahead, TEXT("Story.Mission.VillaSalvi"), TEXT("Story.Mission.HotelRiviera"), 3000, 1);
			All.Add(B.M);
		}
		// 16 ---- Il Treno di Notte
		{
			FMissionBuilder B(16, TEXT("IlTrenoDiNotte"), TEXT("Il Treno di Notte"), Act3,
				TEXT("Dario's alibi was a night train. Find the conductor before Dario's people do."), T);
			UOCObjectiveReach* Go = B.Reach(TEXT("Get to Stazione Centrale"), Stazione, 2000.f);
			Go->SetHourOnStart = 21.f;
			UOCObjectiveEliminate* Men = B.Fight(TEXT("Dario's people got here first: stop them"), Stazione, 5, 1, TEXT("Dario's people"));
			Men->TimeLimitSeconds = 180.f;
			UOCObjectiveReach* Conductor = B.Reach(TEXT("Find the conductor along the tracks"), Stazione + FVector(1500.0, 800.0, 0.0), 500.f);
			Conductor->Characters = { Person(TEXT("Conductor"), EOCFaction::Civilian, Stazione + FVector(1500.0, 800.0, 0.0), false, false, false) };
			B.M->OutroLines = { Line(TEXT("Conductor"), TEXT("Dario Castrovanni? He bought the ticket. He never got on. I said nothing, they paid me to say nothing.")) };
			B.Finish(Stazione + Ahead, TEXT("Story.Mission.HotelRiviera"), TEXT("Story.Mission.IlTrenoDiNotte"), 3500, 1);
			All.Add(B.M);
		}
		// 17 ---- L'Eremo
		{
			FMissionBuilder B(17, TEXT("LEremo"), TEXT("L'Eremo"), Act3,
				TEXT("The Hill families meet at the hermitage. Talk; it can go very wrong."), T);
			B.Reach(TEXT("Go up to the hermitage"), Eremo, 2500.f)->Lines = {
				Line(TEXT("Beppe"), TEXT("The Hill families want a word. Old men, old money. Keep your hands where they can see them.")) };
			UOCObjectiveSurvive* Wrong = B.Hold(TEXT("It went wrong: survive"), Eremo, 60.f, 5, 3);
			Wrong->HostileName = TEXT("Hill families' guards");
			Wrong->Lines = { Line(TEXT("Elder"), TEXT("Dario sends his regards, Castrovanni.")) };
			B.M->OutroLines = { Line(TEXT("Nina"), TEXT("Aurelio, the radio. Dario's gone to the police. He says you killed Matteo. They're coming for you.")) };
			B.Finish(Eremo + FVector(0.0, 3000.0, 0.0), TEXT("Story.Mission.IlTrenoDiNotte"), TEXT("Story.Mission.LEremo"), 4000, 1);
			All.Add(B.M);
		}
		// 18 ---- Il Tradimento
		{
			FMissionBuilder B(18, TEXT("IlTradimento"), TEXT("Il Tradimento"), Act3,
				TEXT("Dario turns the city against you: maximum police heat, every bridge watched. Get out alive."), T);
			UOCObjectiveLoseHeat* Run = B.Add<UOCObjectiveLoseHeat>(TEXT("Every cop in Marevia wants you: lose them"));
			Run->SetHeatOnStart = 5;
			Run->Lines = { Line(TEXT("Radio"), TEXT("...armed and dangerous. Do not approach Aurelio Castrovanni...")) };
			B.Reach(TEXT("Get up to the lookout road; Mancuso will meet you there"), LookoutRoad, 2500.f)->Lines = {
				Line(TEXT("Mancuso"), TEXT("I know it wasn't you. Dario will be at the Belvedere tonight. So will I.")) };
			B.Finish(Townhouse + Ahead, TEXT("Story.Mission.LEremo"), TEXT("Story.Mission.IlTradimento"), 2000, 1);
			All.Add(B.M);
		}
		// 19 ---- Il Belvedere
		{
			FMissionBuilder B(19, TEXT("IlBelvedere"), TEXT("Il Belvedere"), Ending,
				TEXT("Face Dario above the bay. Choose: Revenge or Justice."), T);
			B.Reach(TEXT("Go up to the Belvedere"), Lookout, 3000.f);
			B.Fight(TEXT("Dario brought company"), Lookout, 5, 1, TEXT("Dario's people"));
			UOCObjectiveChoice* Choice = B.Add<UOCObjectiveChoice>(TEXT("Dario, or Mancuso's car. Choose."));
			Choice->OptionA.Label = FText::FromString(TEXT("Revenge"));
			Choice->OptionA.Location = Lookout + FVector(600.0, 0.0, 0.0);
			Choice->OptionA.Milestone = Tag(TEXT("Story.Ending.Revenge"));
			Choice->OptionB.Label = FText::FromString(TEXT("Justice"));
			Choice->OptionB.Location = Lookout + FVector(-600.0, 600.0, 0.0);
			Choice->OptionB.Milestone = Tag(TEXT("Story.Ending.Justice"));
			Choice->Characters = { Person(TEXT("Dario"), EOCFaction::Civilian, Lookout + FVector(600.0, 0.0, 0.0), false, false, false),
				Person(TEXT("Mancuso"), EOCFaction::Ally, Lookout + FVector(-600.0, 600.0, 0.0), true, false, false) };
			Choice->Lines = { Line(TEXT("Dario"), TEXT("He'd have sold the family's name for a clean conscience. I sold it for a future. Somebody had to.")),
				Line(TEXT("Mancuso"), TEXT("Walk to me with him, and it's a courtroom. Walk to him alone, and it's yours to carry."), 5.5f) };
			B.M->OutroLines = { Line(TEXT("Aurelio"), TEXT("For Matteo.") , 3.f, TEXT("Story.Ending.Revenge")),
				Line(TEXT("Mancuso"), TEXT("You kept the city. I hope it was worth it."), 4.5f, TEXT("Story.Ending.Revenge")),
				Line(TEXT("Mancuso"), TEXT("Dario Castrovanni, you're under arrest."), 4.f, TEXT("Story.Ending.Justice")),
				Line(TEXT("Aurelio"), TEXT("The port is yours, Commissario. I want nothing from it."), 4.5f, TEXT("Story.Ending.Justice")) };
			B.Finish(LookoutRoad + Ahead, TEXT("Story.Mission.IlTradimento"), TEXT("Story.Mission.IlBelvedere"), 10000, 1);
			All.Add(B.M);
		}
		// 20 ---- L'Ultimo Traghetto
		{
			FMissionBuilder B(20, TEXT("LUltimoTraghetto"), TEXT("L'Ultimo Traghetto"), Epilogue,
				TEXT("One year later. The last ferry of the day, and a meeting nobody expected."), T);
			UOCObjectiveReach* Pier = B.Reach(TEXT("Catch the last ferry of the day"), FerryPier, 1500.f);
			Pier->SetHourOnStart = 19.f;
			Pier->Lines = { Line(TEXT("Lawyer"), TEXT("Consorzio Levante sends its compliments, Signor Castrovanni. And this photograph."), 4.5f, TEXT("Story.Ending.Revenge")),
				Line(TEXT("Nina"), TEXT("A parcel came for the garage. The melted key. And a ferry ticket, in his handwriting."), 5.f, TEXT("Story.Ending.Justice")) };
			UOCObjectiveSurvive* Cross = B.Hold(TEXT("The crossing to Isola Ventura"), FerryPier, 20.f);
			Cross->Lines = { Line(TEXT(""), TEXT("Isola Ventura. The fortress lights come on, one by one."), 6.f),
				Line(TEXT(""), TEXT("Someone there has been running the Consorzio's business all along. And they knew the Castrovanni name long before the fire."), 7.f) };
			B.M->OutroLines = { Line(TEXT(""), TEXT("End of Part 1. Marevia is yours to roam."), 6.f) };
			B.Finish(FerryPier + FVector(0.0, -2000.0, 0.0), TEXT("Story.Mission.IlBelvedere"), TEXT("Story.Mission.LUltimoTraghetto"), 0, 1);
			All.Add(B.M);
		}

		UOCMissionCatalog* Catalog = CastChecked<UOCMissionCatalog>(OCEd::GetOrCreateDataAsset(TEXT("DA_MissionCatalog"), TEXT("/Game/Missions"), UOCMissionCatalog::StaticClass(), T));
		Catalog->Modify();
		Catalog->Missions.Reset();
		for (UOCMissionData* M : All)
		{
			Catalog->Missions.Add(M);
		}
		OCEd::Save(Catalog);
		OCEd::Log(T, FString::Printf(TEXT("authored the campaign: %d missions"), All.Num()));
		return true;
	}

	bool VerifyM1()
	{
		FVerify V;
		UBlueprint* Player = CastChecked<UBlueprint>(OCEd::Require(TEXT("/Game/Core/Player/BP_OCPlayerCharacter")));
		UObject* PlayerCdo = Cdo(Player);
		V.Check(TEXT("player InputConfig"), GetObjectProp(PlayerCdo, TEXT("InputConfig")) != nullptr);
		UObject* Mesh = GetObjectProp(PlayerCdo, TEXT("BodyMesh"));
		V.Check(TEXT("player BodyMesh"), Mesh != nullptr, GetNameSafe(Mesh));
		UObject* Anim = GetObjectProp(PlayerCdo, TEXT("BodyAnimClass"));
		V.Check(TEXT("player BodyAnimClass"), Anim != nullptr, GetNameSafe(Anim));
		UBlueprint* Mode = CastChecked<UBlueprint>(OCEd::Require(TEXT("/Game/Core/BP_OCGameMode")));
		UObject* Pawn = GetObjectProp(Cdo(Mode), TEXT("DefaultPawnClass"));
		V.Check(TEXT("game mode pawn"), Pawn == Player->GeneratedClass, GetNameSafe(Pawn));
		UBlueprint* Abp = CastChecked<UBlueprint>(OCEd::Require(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed")));
		UClass* Parent = UBlueprintEditorLibrary::GetBlueprintParentClass(Abp);
		V.Check(TEXT("ABP_Unarmed parent"), Parent == UOCCharacterAnimInstance::StaticClass(), GetNameSafe(Parent));
		const TPair<const TCHAR*, int32> Contexts[] = { { TEXT("IMC_OnFoot"), 19 }, { TEXT("IMC_Aiming"), 2 } };
		for (const auto& C : Contexts)
		{
			UInputMappingContext* Imc = CastChecked<UInputMappingContext>(OCEd::Require(FString(InputDir) / C.Key));
			const TArray<FEnhancedActionKeyMapping>& Maps = Imc->GetMappings();
			V.Check(FString::Printf(TEXT("%s mapping count"), C.Key), Maps.Num() == C.Value, FString::FromInt(Maps.Num()));
			for (const FEnhancedActionKeyMapping& M : Maps)
			{
				TArray<FString> Mods, Trigs;
				for (const UInputModifier* Mod : M.Modifiers) { Mods.Add(GetNameSafe(Mod ? Mod->GetClass() : nullptr)); }
				for (const UInputTrigger* T : M.Triggers) { Trigs.Add(FString::Printf(TEXT("%s(%.2f)"), *GetNameSafe(T ? T->GetClass() : nullptr), T ? T->ActuationThreshold : 0.0f)); }
				UE_LOG(LogOpenCity, Display, TEXT("OCVERIFY      %s: %s <- %s [%s] [%s]"), C.Key, *GetNameSafe(M.Action), *M.Key.ToString(),
					*FString::Join(Mods, TEXT(", ")), *FString::Join(Trigs, TEXT(", ")));
				V.Check(FString::Printf(TEXT("%s %s has action"), C.Key, *M.Key.ToString()), M.Action != nullptr);
			}
		}
		const bool bLegacy = GetDefault<UInputSettings>()->bEnableLegacyInputScales;
		V.Check(TEXT("legacy input scales on (look mappings depend on it)"), bLegacy, bLegacy ? TEXT("True") : TEXT("False"));
		UObject* Cfg = OCEd::Require(TEXT("/Game/Core/Input/DA_OCInputConfig"));
		for (const TCHAR* Prop : { TEXT("OnFootContext"), TEXT("AimingContext"), TEXT("Move"), TEXT("Look"), TEXT("Jump"), TEXT("Sprint"),
			TEXT("SprintToggle"), TEXT("Crouch"), TEXT("Aim"), TEXT("SwapShoulder"), TEXT("Interact") })
		{
			V.Check(FString::Printf(TEXT("input config %s"), Prop), GetObjectProp(Cfg, Prop) != nullptr);
		}
		UE_LOG(LogOpenCity, Display, TEXT("OCVERIFY DONE, %d failure(s)"), V.Fails);
		return V.Fails == 0;
	}

	bool VerifyM2()
	{
		FVerify V;
		for (const TCHAR* Name : { TEXT("Coupe"), TEXT("Offroad"), TEXT("Bike") })
		{
			UBlueprint* Bp = CastChecked<UBlueprint>(OCEd::Require(FString::Printf(TEXT("/Game/Vehicles/Blueprints/BP_OCVehicle_%s"), Name)));
			UOCVehicleData* Data = Cast<UOCVehicleData>(GetObjectProp(Cdo(Bp), TEXT("VehicleData")));
			V.Check(FString::Printf(TEXT("BP_OCVehicle_%s VehicleData"), Name), Data != nullptr, GetNameSafe(Data));
			V.Check(FString::Printf(TEXT("BP_OCVehicle_%s InputConfig"), Name), GetObjectProp(Cdo(Bp), TEXT("InputConfig")) != nullptr);
			if (Data)
			{
				V.Check(FString::Printf(TEXT("DA_Vehicle_%s mesh"), Name), Data->Mesh != nullptr);
				V.Check(FString::Printf(TEXT("DA_Vehicle_%s 4 wheels"), Name), Data->WheelSetups.Num() == 4);
				V.Check(FString::Printf(TEXT("DA_Vehicle_%s torque curve"), Name), Data->TorqueCurvePoints.Num() > 0);
			}
		}
		GEditor->GetEditorSubsystem<ULevelEditorSubsystem>()->LoadLevel(TEXT("/Game/Maps/Dev/L_DevDriving"));
		for (AActor* A : GEditor->GetEditorSubsystem<UEditorActorSubsystem>()->GetAllLevelActors())
		{
			if (AOCVehicle* Veh = Cast<AOCVehicle>(A))
			{
				V.Check(FString::Printf(TEXT("placed %s VehicleData"), *Veh->GetActorLabel()), Veh->GetVehicleData() != nullptr, GetNameSafe(Veh->GetVehicleData()));
			}
		}
		UE_LOG(LogOpenCity, Display, TEXT("OCVERIFY DONE, %d failure(s)"), V.Fails);
		return V.Fails == 0;
	}
}

UOCMilestoneCommandlet::UOCMilestoneCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UOCMilestoneCommandlet::Main(const FString& Params)
{
	FString StepList;
	if (!FParse::Value(*Params, TEXT("steps="), StepList, /*bShouldStopOnSeparator*/ false))
	{
		UE_LOG(LogOpenCity, Error, TEXT("usage: -run=OCMilestone -steps=m0,m1,m2,m6,m8,verify-m1,verify-m2"));
		return 1;
	}
	TArray<FString> Steps;
	StepList.ParseIntoArray(Steps, TEXT(","));
	for (const FString& Step : Steps)
	{
		bool bOk = false;
		if (Step == TEXT("m0")) { bOk = OCMilestone::SetupM0(); }
		else if (Step == TEXT("m1")) { bOk = OCMilestone::SetupM1(); }
		else if (Step == TEXT("m2")) { bOk = OCMilestone::SetupM2(); }
		else if (Step == TEXT("m6")) { bOk = OCMilestone::SetupM6(); }
		else if (Step == TEXT("m8")) { bOk = OCMilestone::SetupM8(); }
		else if (Step == TEXT("verify-m1")) { bOk = OCMilestone::VerifyM1(); }
		else if (Step == TEXT("verify-m2")) { bOk = OCMilestone::VerifyM2(); }
		else { UE_LOG(LogOpenCity, Error, TEXT("OCMilestone: unknown step %s"), *Step); }
		if (!bOk)
		{
			UE_LOG(LogOpenCity, Error, TEXT("OCMilestone: step %s FAILED"), *Step);
			return 1;
		}
	}
	UE_LOG(LogOpenCity, Display, TEXT("OCMilestone: done (%s)"), *StepList);
	return 0;
}
