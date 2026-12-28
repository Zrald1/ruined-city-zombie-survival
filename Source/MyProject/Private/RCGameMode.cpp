// Ruined City game mode shell implementation (Stage 1).
#include "RCGameMode.h"
#include "SoldierCharacter.h"
#include "RC.h"
#include "RCGameState.h"
#include "RCPlayerController.h"
#include "RCPlayerHUD.h"
#include "RCPlayerCharacter.h" // S1-player (frozen name per stages/stage-1.md: IRCInteractable::OnInteract).
#include "RCObjectiveManager.h"
#include "RCCoachDirector.h"
#include "RCSpawnDirector.h"
#include "RCCheckpointTrigger.h"
#include "RCSaveSubsystem.h"
#include "RCGameAudio.h"
#include "RCTrapBase.h"
#include "RCTripwireTrap.h"
#include "RCGlassTrap.h"
#include "RCCraneTrap.h"
#include "RCSniperTrap.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/PointLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"

ARCGameMode::ARCGameMode()
{
	GameStateClass = ARCGameState::StaticClass();
	PlayerControllerClass = ARCPlayerController::StaticClass();
	DefaultPawnClass = ARCPlayerCharacter::StaticClass(); // Counter-Strike-style first-person survivor: hands + rifle only
	HUDClass = ARCPlayerHUD::StaticClass(); // scope reticle + ammo line
}

void ARCGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	UE_LOG(LogRC, Log, TEXT("RCGameMode::InitGame map=%s options=%s"), *MapName, *Options);
}

void ARCGameMode::StartPlay()
{
	Super::StartPlay();
	// Quiet 2D city ambience loop for the whole run.
	if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
	{
		Audio->StartAmbience();
	}
	SpawnDaylight();
	SpawnRunManagers();
	SpawnCheckpointTriggers();
	SpawnTraps();
	UE_LOG(LogRC, Log, TEXT("Ruined City run started."));
}

void ARCGameMode::SpawnDaylight()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector Center = ARCObjectiveManager::LayoutMetersToWorld(180.0f, 120.0f);
	// Sun: retune a level-placed directional light too, so a dark map still
	// gets forced to day.
	ADirectionalLight* Sun = Cast<ADirectionalLight>(
		UGameplayStatics::GetActorOfClass(this, ADirectionalLight::StaticClass()));
	if (!Sun)
	{
		Sun = World->SpawnActor<ADirectionalLight>(
			Center + FVector(0.0f, 0.0f, 12000.0f), FRotator(-52.0f, -125.0f, 0.0f));
	}
	if (Sun && Sun->GetLightComponent())
	{
		// Intensity is physical lux in UE5 — ~100k lux is noon sun.
		Sun->GetLightComponent()->SetIntensity(100000.0f);
		Sun->GetLightComponent()->SetLightColor(FLinearColor(1.0f, 0.96f, 0.88f));
		Sun->GetLightComponent()->SetCastShadows(true);
		Sun->Tags.Add(TEXT("RC_Sun"));
	}

	// Procedural blue sky + skylight ambient so the background is daylight.
	if (UGameplayStatics::GetActorOfClass(this, ASkyAtmosphere::StaticClass()) == nullptr)
	{
		World->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
	}
	if (UGameplayStatics::GetActorOfClass(this, ASkyLight::StaticClass()) == nullptr)
	{
		World->SpawnActor<ASkyLight>(Center + FVector(0.0f, 0.0f, 2000.0f),
			FRotator::ZeroRotator);
	}
}

#if 0 // Night rig: kept for re-enable — moon mesh, craters, glow.
	const FVector MoonLocation = Center + FVector(-9000.0f, -6500.0f, 14500.0f);
	const FVector ToCity = (Center - MoonLocation).GetSafeNormal();
	const float MoonRadiusCm = 350.0f;
	AActor* MoonActor = World->SpawnActor<AActor>(MoonLocation, FRotator::ZeroRotator);
	if (!MoonActor)
	{
		return;
	}
	MoonActor->Tags.Add(TEXT("RC_Moon"));
	UStaticMeshComponent* MoonMesh = NewObject<UStaticMeshComponent>(MoonActor, TEXT("MoonMesh"));
	if (!MoonMesh)
	{
		MoonActor->Destroy();
		return;
	}
	MoonActor->SetRootComponent(MoonMesh);
	MoonMesh->RegisterComponent();
	if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		MoonMesh->SetStaticMesh(Sphere);
	}
	UMaterialInterface* MoonMaterial = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Engine/ArtTools/RenderToTexture/Materials/Debug/M_Emissive_Color.M_Emissive_Color"));
	if (!MoonMaterial)
	{
		MoonMaterial = LoadObject<UMaterialInterface>(nullptr,
			TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (MoonMaterial)
	{
		MoonMesh->SetMaterial(0, MoonMaterial);
	}
	if (UMaterialInstanceDynamic* MoonMID = MoonMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		const FLinearColor MoonColor(0.58f, 0.74f, 1.0f, 1.0f);
		MoonMID->SetVectorParameterValue(TEXT("Color"), MoonColor);
		MoonMID->SetVectorParameterValue(TEXT("EmissiveColor"), MoonColor);
		MoonMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 5.0f);
	}
	MoonMesh->SetWorldScale3D(FVector(MoonRadiusCm * 2.0f / 100.0f));
	MoonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MoonMesh->SetCastShadow(false);
	MoonMesh->SetVisibility(true);

	const FVector Right = FVector::CrossProduct(FVector::UpVector, ToCity).GetSafeNormal();
	const FVector Up = FVector::CrossProduct(ToCity, Right).GetSafeNormal();
	const FRotator CraterRot = FQuat::FindBetweenNormals(FVector::UpVector, ToCity).Rotator();
	struct FMoonCrater { float X; float Y; float SX; float SY; float SZ; };
	const FMoonCrater Craters[] = {
		{ -95.0f,  75.0f, 58.0f, 40.0f, 10.0f },
		{  70.0f,  35.0f, 42.0f, 32.0f,  9.0f },
		{  20.0f, -85.0f, 72.0f, 46.0f, 11.0f },
		{ 125.0f, -55.0f, 28.0f, 22.0f,  7.0f }
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Craters); ++Index)
	{
		const FMoonCrater& C = Craters[Index];
		UStaticMeshComponent* Crater = NewObject<UStaticMeshComponent>(MoonActor,
			*FString::Printf(TEXT("MoonCrater%d"), Index));
		if (!Crater)
		{
			continue;
		}
		Crater->SetupAttachment(MoonMesh);
		Crater->RegisterComponent();
		if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
		{
			Crater->SetStaticMesh(Sphere);
		}
		if (MoonMaterial)
		{
			Crater->SetMaterial(0, MoonMaterial);
		}
		if (UMaterialInstanceDynamic* CraterMID = Crater->CreateAndSetMaterialInstanceDynamic(0))
		{
			const FLinearColor CraterColor(0.055f, 0.085f, 0.16f, 1.0f);
			CraterMID->SetVectorParameterValue(TEXT("Color"), CraterColor);
			CraterMID->SetVectorParameterValue(TEXT("EmissiveColor"), CraterColor);
			CraterMID->SetScalarParameterValue(TEXT("EmissiveStrength"), 0.35f);
		}
		Crater->SetWorldLocation(MoonLocation + ToCity * (MoonRadiusCm * 0.97f) + Right * C.X + Up * C.Y);
		Crater->SetWorldRotation(CraterRot);
		Crater->SetWorldScale3D(FVector(C.SX, C.SY, C.SZ));
		Crater->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Crater->SetCastShadow(false);
	}

	if (UPointLightComponent* MoonGlow = NewObject<UPointLightComponent>(MoonActor, TEXT("MoonGlow")))
	{
		MoonGlow->SetupAttachment(MoonMesh);
		MoonGlow->RegisterComponent();
		MoonGlow->SetWorldLocation(MoonLocation + ToCity * (MoonRadiusCm * 1.15f));
		MoonGlow->SetIntensity(450000.0f);
		MoonGlow->SetAttenuationRadius(22000.0f);
		MoonGlow->SetSourceRadius(MoonRadiusCm);
		MoonGlow->SetLightColor(FLinearColor(0.48f, 0.64f, 1.0f));
		MoonGlow->SetCastShadows(false);
	}
#endif

void ARCGameMode::SpawnRunManagers()
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	// Level-placed actors win; spawn only what the level does not provide.
	if (UGameplayStatics::GetActorOfClass(this, ARCObjectiveManager::StaticClass()) == nullptr)
	{
		World->SpawnActor<ARCObjectiveManager>();
	}
	if (UGameplayStatics::GetActorOfClass(this, ARCCoachDirector::StaticClass()) == nullptr)
	{
		World->SpawnActor<ARCCoachDirector>();
	}
	if (UGameplayStatics::GetActorOfClass(this, ARCSpawnDirector::StaticClass()) == nullptr)
	{
		World->SpawnActor<ARCSpawnDirector>();
	}
}

void ARCGameMode::SpawnCheckpointTriggers()
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	struct FRCCheckpointRow { const TCHAR* Name; float X_M; float Z_M; bool bHeal; };
	const FRCCheckpointRow Rows[2] = {
		{ TEXT("START_CRASH"), 180.0f, 222.0f, false },
		{ TEXT("PLAZA_SHELTER"), 153.0f, 157.0f, true },
	};
	for (const FRCCheckpointRow& Row : Rows)
	{
		const FVector Spot = ARCObjectiveManager::LayoutMetersToWorld(Row.X_M, Row.Z_M);
		// Face north along the south-to-north escape route (layout -Z = world -X).
		const FTransform Tm(FRotator(0.0f, 180.0f, 0.0f), Spot + FVector(0.0f, 0.0f, 100.0f));
		ARCCheckpointTrigger* T = World->SpawnActorDeferred<ARCCheckpointTrigger>(
			ARCCheckpointTrigger::StaticClass(), Tm, this, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (T == nullptr)
		{
			continue;
		}
		T->CheckpointName = FName(Row.Name);
		T->bHealSquad = Row.bHeal;
		UGameplayStatics::FinishSpawningActor(T, Tm);
	}
}

void ARCGameMode::RestartPlayer(AController* NewPlayer)
{
	if (!NewPlayer)
	{
		UE_LOG(LogRC, Warning, TEXT("RCGameMode::RestartPlayer called with null controller."));
		return;
	}
	Super::RestartPlayer(NewPlayer);
	UE_LOG(LogRC, Verbose, TEXT("RCGameMode::RestartPlayer %s"), *NewPlayer->GetName());
}

void ARCGameMode::NotifyObjectiveCompleted(int32 ObjectiveId)
{
	if (!HasAuthority())
	{
		return;
	}
	UWorld* World = GetWorld();
	if (ARCGameState* RCState = Cast<ARCGameState>(World ? World->GetGameState() : nullptr))
	{
		RCState->SetCurrentObjective(FMath::Max(RCState->GetCurrentObjectiveIndex(), ObjectiveId + 1));
	}
	const FText Label = GetObjectiveLabel(ObjectiveId);
	OnObjectiveChanged.Broadcast(ObjectiveId, Label);
	UE_LOG(LogRC, Log, TEXT("Objective %d completed: %s"), ObjectiveId, *Label.ToString());
}

bool ARCGameMode::IsObjectiveUnlocked(int32 ObjectiveId) const
{
	const UWorld* World = GetWorld();
	const ARCGameState* RCState = Cast<ARCGameState>(World ? World->GetGameState() : nullptr);
	const int32 Current = RCState ? RCState->GetCurrentObjectiveIndex() : 0;
	return ObjectiveId <= Current;
}

FText ARCGameMode::GetObjectiveLabel(int32 ObjectiveId) const
{
	// Placeholder label; S3 overrides with spec labels (Power Key, Armory Vault, ...).
	return FText::FromString(FString::Printf(TEXT("Objective %d"), ObjectiveId));
}

void ARCGameMode::SpawnTraps()
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	// Anchors MUST match the S4 contract in RCCoachDirector.h.
	struct FRCTrapRow
	{
		const TCHAR* Id;
		TSubclassOf<ARCTrapBase> Class;
		ERCTrapKind Kind;
		const TCHAR* Cause;
		float X_M;
		float Z_M;
		float TriggerM;
		float TelegraphS;
		float KillM;
		bool bOneShot;
		float ResetS;
	};
	const FRCTrapRow Rows[7] = {
		{ TEXT("TRAP_COLLAPSE"), ARCTrapBase::StaticClass(), ERCTrapKind::CollapseSlab, TEXT("TrapSlab"), 100.0f, 85.0f, 3.4f, 0.35f, 4.0f, true, 5.0f },
		{ TEXT("TRAP_GAS"), ARCTrapBase::StaticClass(), ERCTrapKind::GasPocket, TEXT("TrapGas"), 292.0f, 72.0f, 6.5f, 0.1f, 18.0f, false, 2.0f },
		{ TEXT("TRAP_GLASS"), ARCGlassTrap::StaticClass(), ERCTrapKind::GlassField, TEXT("TrapGlass"), 285.0f, 185.0f, 4.0f, 0.2f, 0.0f, false, 20.0f },
		{ TEXT("TRAP_ELECTRIC"), ARCTrapBase::StaticClass(), ERCTrapKind::CanalElectric, TEXT("TrapCanal"), 85.0f, 175.0f, 6.8f, 2.5f, 5.6f, false, 3.0f },
		{ TEXT("TRAP_TRIPWIRE"), ARCTripwireTrap::StaticClass(), ERCTrapKind::Tripwire, TEXT("TrapWire"), 276.0f, 168.0f, 3.0f, 1.0f, 2.2f, true, 5.0f },
		{ TEXT("TRAP_CRANE"), ARCCraneTrap::StaticClass(), ERCTrapKind::CraneLoad, TEXT("TrapCrane"), 300.0f, 105.0f, 4.2f, 0.6f, 9.0f, true, 5.0f },
		{ TEXT("TRAP_SNIPER"), ARCSniperTrap::StaticClass(), ERCTrapKind::SniperNest, TEXT("TrapSniper"), 270.0f, 135.0f, 8.5f, 1.5f, 12.0f, false, 4.0f },
	};
	for (const FRCTrapRow& Row : Rows)
	{
		const FVector Spot = ARCObjectiveManager::LayoutMetersToWorld(Row.X_M, Row.Z_M);
		const FTransform Tm(FRotator::ZeroRotator, Spot + FVector(0.0f, 0.0f, 100.0f));
		ARCTrapBase* T = World->SpawnActorDeferred<ARCTrapBase>(
			Row.Class, Tm, this, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (T == nullptr)
		{
			continue;
		}
		T->TrapId = FName(Row.Id);
		T->Kind = Row.Kind;
		T->CauseTag = FName(Row.Cause);
		T->TriggerRadiusM = Row.TriggerM;
		T->TelegraphS = Row.TelegraphS;
		T->KillRadiusM = Row.KillM;
		T->bOneShot = Row.bOneShot;
		T->ResetDelayS = Row.ResetS;
		UGameplayStatics::FinishSpawningActor(T, Tm);
	}
	UE_LOG(LogRC, Log, TEXT("RCGameMode: 7 traps spawned."));
}

void ARCGameMode::HandlePlayerDeath(AController* DeadController)
{
	if (!HasAuthority())
	{
		return;
	}
	OnPlayerDied.Broadcast(DeadController);
	// Time-loop rule: death always restarts the battlefield (wake up, same war).
	ShowHUDToast(FText::FromString(TEXT("You died -- the dream resets. Waking up...")));
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(4116, 4.0f, FColor::Red,
			TEXT("KIA -- the battlefield resets. You wake up again."));
	}
	UE_LOG(LogRC, Log, TEXT("Player died; restarting the battlefield (time loop)."));
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(LoopRestartTimer, this,
			&ARCGameMode::RestartLoopBattlefield, LoopRestartDelay, false);
	}
}

void ARCGameMode::RestartLoopBattlefield()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Full map reload: zombies, ammo, objectives, traps -- everything resets.
	const FString MapName = UGameplayStatics::GetCurrentLevelName(World, true);
	UE_LOG(LogRC, Log, TEXT("Time loop: reloading map %s"), *MapName);
	UGameplayStatics::OpenLevel(World, FName(*MapName));
}

void ARCGameMode::RequestRespawn(AController* Controller)
{
	if (!Controller)
	{
		return;
	}
	RestartPlayer(Controller);
}

void ARCGameMode::ShowHUDToast(const FText& Message)
{
	OnHUDToast.Broadcast(Message);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (ARCPlayerController* RCPC = Cast<ARCPlayerController>(It->Get()))
		{
			RCPC->Client_ShowToast(Message);
		}
	}
}
