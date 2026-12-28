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
#include "RCDayNightCycle.h"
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
	SpawnDayNightCycle();
	SpawnRunManagers();
	SpawnCheckpointTriggers();
	SpawnTraps();
	UE_LOG(LogRC, Log, TEXT("Ruined City run started."));
}

void ARCGameMode::SpawnDayNightCycle()
{
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	// Progress-driven sunset/moonrise: drives RC_Sun_Afternoon / RC_SkyLight /
	// RC_PostProcess / RC_Fog_Haze + a runtime moon from player progress.
	if (UGameplayStatics::GetActorOfClass(this, ARCDayNightCycle::StaticClass()) == nullptr)
	{
		World->SpawnActor<ARCDayNightCycle>();
	}
}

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
