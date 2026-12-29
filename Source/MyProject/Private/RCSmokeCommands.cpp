// Ruined City -- smoke console command (Stage 5, solo-authored).
// `rc.smoke` spawns the scripted runner in the live game world. Headless:
// UnrealEditor.exe <uproject> <map> -game -unattended -ExecCmds="rc.smoke" -log
#include "RCSmokeRunner.h"
#include "RCStairProbeRunner.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

static void RCRunSmoke(const TArray<FString>& Args)
{
	(void)Args;
	if (GEngine == nullptr)
	{
		return;
	}
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		UWorld* World = Ctx.World();
		if (World != nullptr && Ctx.WorldType == EWorldType::Game)
		{
			World->SpawnActor<ARCSmokeRunner>();
			return;
		}
	}
}

static FAutoConsoleCommand RCRunSmokeCommand(
	TEXT("rc.smoke"),
	TEXT("Run the scripted Ruined City gameplay smoke test."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RCRunSmoke));

static void RCRunInputProbe(const TArray<FString>& Args)
{
	(void)Args;
	if (GEngine == nullptr)
	{
		return;
	}
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		UWorld* World = Ctx.World();
		if (World != nullptr && Ctx.WorldType == EWorldType::Game)
		{
			World->SpawnActor<ARCInputProbeRunner>();
			return;
		}
	}
}

static FAutoConsoleCommand RCRunInputProbeCommand(
	TEXT("rc.inputprobe"),
	TEXT("Measure real player input effects for look and jump."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RCRunInputProbe));

static void RCRunZombieMoveProbe(const TArray<FString>& Args)
{
	(void)Args;
	if (GEngine == nullptr)
	{
		return;
	}
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		UWorld* World = Ctx.World();
		if (World != nullptr && Ctx.WorldType == EWorldType::Game)
		{
			World->SpawnActor<ARCZombieMoveProbeRunner>();
			return;
		}
	}
}

static FAutoConsoleCommand RCRunZombieMoveProbeCommand(
	TEXT("rc.zombiemoveprobe"),
	TEXT("Measure real zombie locomotion over ten seconds."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RCRunZombieMoveProbe));

static void RCRunZombieChaseProbe(const TArray<FString>& Args)
{
	(void)Args;
	if (GEngine == nullptr)
	{
		return;
	}
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		UWorld* World = Ctx.World();
		if (World != nullptr && Ctx.WorldType == EWorldType::Game)
		{
			World->SpawnActor<ARCZombieChaseProbeRunner>();
			return;
		}
	}
}

static FAutoConsoleCommand RCRunZombieChaseProbeCommand(
	TEXT("rc.zombiechaseprobe"),
	TEXT("Measure whether a zombie detects, chases, and closes on the player."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RCRunZombieChaseProbe));

static bool RCStairProbeSpawned = false;

static bool RCTrySpawnStairProbe()
{
	if (RCStairProbeSpawned || GEngine == nullptr)
	{
		return RCStairProbeSpawned;
	}
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		UWorld* World = Ctx.World();
		if (World != nullptr && Ctx.WorldType == EWorldType::Game)
		{
			World->SpawnActor<ARCStairProbeRunner>();
			RCStairProbeSpawned = true;
			return true;
		}
	}
	return false;
}

static void RCRunStairProbe(const TArray<FString>& Args)
{
	(void)Args;
	// -ExecCmds fires before the Game world travel completes, so a direct
	// spawn silently no-ops on most runs. Keep retrying on end-of-frame until
	// the Game world exists (one-shot guarded by RCStairProbeSpawned).
	RCStairProbeSpawned = false;
	if (RCTrySpawnStairProbe())
	{
		return;
	}
	FCoreDelegates::OnEndFrame.AddStatic(
		[]()
		{
			RCTrySpawnStairProbe();
		});
}

static FAutoConsoleCommand RCRunStairProbeCommand(
	TEXT("rc.stairprobe"),
	TEXT("Walk the player up the corner-market stair and log the z progression."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RCRunStairProbe));
