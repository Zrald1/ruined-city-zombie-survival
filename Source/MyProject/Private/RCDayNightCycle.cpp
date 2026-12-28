// Ruined City -- progress-driven sunset / moonrise lighting director.
//
// Drives the level's existing lighting actors (RC_Sun_Afternoon, RC_SkyLight,
// RC_Fog_Haze, RC_PostProcess) plus a runtime-spawned moon directional light
// from warm late afternoon (progress 0, player at the start crash, X~22200)
// through sunset at the middle of the city (progress ~0.53, X~11000) to a
// moonlit night at the exit (progress 1, X~1200).
//
// Curves (progress p in 0..1):
//   Sun pitch      : -28 deg at p=0 -> 0 deg (horizon) at p=0.5 -> +12 deg at p=1
//   Sun intensity  : 100000 lux (validated daytime look), smoothstep fade p 0.35 -> 0.85
//   Sun color      : warms toward orange as the sun nears the horizon
//   Moon intensity : 0 until p=0.45, smoothstep to 120 lux at p=0.85..1 (gameplay value)
//   SkyLight       : 0.6 -> 0.10 (never 0), smoothstep p 0.30 -> 1.0
//   Exposure EV100 : 10.2 -> 4.6 (min=max on the unbound PP volume),
//                    same smoothstep p 0.30 -> 1.0 (lower EV100 = brighter)
//   Fog            : density 0.0015 -> 0.0026, warm -> cool blue haze
//
// Debug: console command `rc.night <0..1>` forces progress, `rc.night -1`
// returns to player-driven mode, `rc.night` alone logs the current progress.

#include "RCDayNightCycle.h"

#include "RC.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "UObject/UnrealType.h"

#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"

namespace
{
	// Sun colour: generator's warm late afternoon (255,208,162) -> horizon orange.
	const FLinearColor DaySunColor(1.0f, 208.0f / 255.0f, 162.0f / 255.0f, 1.0f);
	const FLinearColor HorizonSunColor(1.0f, 0.48f, 0.24f, 1.0f);
	// Soft blue-white moon.
	const FLinearColor MoonColor(0.55f, 0.70f, 1.0f, 1.0f);
	// Fog haze: warm afternoon -> cool night blue.
	const FLinearColor DayFogColor(198.0f / 255.0f, 176.0f / 255.0f, 152.0f / 255.0f, 1.0f);
	const FLinearColor NightFogColor(90.0f / 255.0f, 110.0f / 255.0f, 150.0f / 255.0f, 1.0f);
	constexpr float DayFogDensity = 0.0015f;
	constexpr float NightFogDensity = 0.0026f;

	float Smoothstep01(float X)
	{
		X = FMath::Clamp(X, 0.0f, 1.0f);
		return X * X * (3.0f - 2.0f * X);
	}

	bool ActorMatchesLabel(const AActor* Actor, const TCHAR* Label)
	{
		if (!Actor)
		{
			return false;
		}
#if WITH_EDITOR
		if (Actor->GetActorLabel().Equals(Label, ESearchCase::IgnoreCase))
		{
			return true;
		}
#endif
		const FString Name(Label);
		return Actor->GetName().Equals(Name, ESearchCase::IgnoreCase) || Actor->ActorHasTag(FName(Label));
	}

	/**
	 * Mark a directional light as an atmosphere sun light (SkyAtmosphere then
	 * tints the sky for it) at a slot index: 0 = sun, 1 = moon. Done through
	 * reflection so either the UE5 property name works.
	 */
	void ConfigureAtmosphereSunLight(UDirectionalLightComponent* Light, int32 Index)
	{
		if (!Light)
		{
			return;
		}
		Light->SetMobility(EComponentMobility::Movable);
		UClass* Cls = UDirectionalLightComponent::StaticClass();
		if (FBoolProperty* P = FindFProperty<FBoolProperty>(Cls, TEXT("bUsedAsAtmosphereSunLight")))
		{
			P->SetPropertyValue_InContainer(Light, true);
		}
		else if (FBoolProperty* P2 = FindFProperty<FBoolProperty>(Cls, TEXT("bAtmosphereSunLight")))
		{
			P2->SetPropertyValue_InContainer(Light, true);
		}
		if (FIntProperty* I = FindFProperty<FIntProperty>(Cls, TEXT("AtmosphereSunLightIndex")))
		{
			I->SetPropertyValue_InContainer(Light, Index);
		}
	}

	ARCDayNightCycle* FindCycle(UWorld* World)
	{
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<ARCDayNightCycle> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}
}

ARCDayNightCycle::ARCDayNightCycle()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	// Cheap: lighting only needs to update ~20 Hz.
	PrimaryActorTick.TickInterval = 0.05f;
}

void ARCDayNightCycle::BeginPlay()
{
	Super::BeginPlay();
	ResolveLighting();
	EnsureMoon();
	ApplyProgress(ComputePlayerProgress());
}

void ARCDayNightCycle::ResolveLighting()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// ---- Sun (RC_Sun_Afternoon) ----
	if (!Sun.IsValid())
	{
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			ADirectionalLight* L = *It;
			if (L && !L->ActorHasTag(TEXT("RC_Moon")) && ActorMatchesLabel(L, TEXT("RC_Sun_Afternoon")))
			{
				Sun = L;
				break;
			}
		}
	}
	if (!Sun.IsValid())
	{
		// Fallback: any non-moon directional light (the game mode tags its own RC_Sun).
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			ADirectionalLight* L = *It;
			if (L && !L->ActorHasTag(TEXT("RC_Moon")))
			{
				Sun = L;
				UE_LOG(LogRC, Warning, TEXT("RCDayNightCycle: RC_Sun_Afternoon not found, falling back to directional light %s."), *L->GetName());
				break;
			}
		}
	}
	if (!bResolvedSun)
	{
		bResolvedSun = true;
		if (ADirectionalLight* SunPtr = Sun.Get())
		{
			SunYaw = SunPtr->GetActorRotation().Yaw;
			if (UDirectionalLightComponent* LC = Cast<UDirectionalLightComponent>(SunPtr->GetLightComponent()))
			{
				ConfigureAtmosphereSunLight(LC, 0);
				LC->SetCastShadows(true);
			}
		}
		else
		{
			UE_LOG(LogRC, Warning, TEXT("RCDayNightCycle: no sun directional light found; sun animation skipped."));
		}
	}

	// ---- SkyLight (RC_SkyLight) ----
	if (!SkyActor.IsValid())
	{
		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			if (ActorMatchesLabel(*It, TEXT("RC_SkyLight")))
			{
				SkyActor = *It;
				break;
			}
		}
	}
	if (!SkyActor.IsValid())
	{
		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			SkyActor = *It;
			break;
		}
	}
	if (!bResolvedSky)
	{
		bResolvedSky = true;
		if (ASkyLight* SkyPtr = SkyActor.Get())
		{
			if (USkyLightComponent* SC = SkyPtr->GetLightComponent())
			{
				SC->SetMobility(EComponentMobility::Movable);
			}
		}
		else
		{
			UE_LOG(LogRC, Warning, TEXT("RCDayNightCycle: no skylight found; ambient dim skipped."));
		}
	}

	// ---- Fog (RC_Fog_Haze) ----
	if (!FogActor.IsValid())
	{
		for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
		{
			if (ActorMatchesLabel(*It, TEXT("RC_Fog_Haze")))
			{
				FogActor = *It;
				break;
			}
		}
	}
	if (!FogActor.IsValid())
	{
		for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
		{
			FogActor = *It;
			break;
		}
	}
	if (!bResolvedFog)
	{
		bResolvedFog = true;
		if (!FogActor.IsValid())
		{
			UE_LOG(LogRC, Warning, TEXT("RCDayNightCycle: no exponential height fog found; fog tint skipped."));
		}
	}

	// ---- PostProcessVolume (RC_PostProcess, unbound) ----
	if (!PostVolume.IsValid())
	{
		APostProcessVolume* Fallback = nullptr;
		for (TActorIterator<APostProcessVolume> It(World); It; ++It)
		{
			APostProcessVolume* V = *It;
			if (!V)
			{
				continue;
			}
			if (ActorMatchesLabel(V, TEXT("RC_PostProcess")))
			{
				PostVolume = V;
				break;
			}
			if (!Fallback && V->bUnbound)
			{
				Fallback = V;
			}
		}
		if (!PostVolume.IsValid() && Fallback)
		{
			PostVolume = Fallback;
		}
	}
	if (!bResolvedPost)
	{
		bResolvedPost = true;
		if (!PostVolume.IsValid())
		{
			UE_LOG(LogRC, Warning, TEXT("RCDayNightCycle: no post-process volume found; exposure curve skipped."));
		}
	}
}

void ARCDayNightCycle::EnsureMoon()
{
	if (Moon.IsValid())
	{
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Opposite-ish side of the sky from the sun, well above the horizon.
	const float MoonYaw = SunYaw + 180.0f;
	const FRotator MoonRot(-32.0f, MoonYaw, 0.0f);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADirectionalLight* NewMoon = World->SpawnActor<ADirectionalLight>(
		ADirectionalLight::StaticClass(), FVector(0.0f, 0.0f, 12000.0f), MoonRot, Params);
	if (!NewMoon)
	{
		UE_LOG(LogRC, Warning, TEXT("RCDayNightCycle: failed to spawn moon directional light; nights stay sun-less."));
		return;
	}
	NewMoon->Tags.Add(TEXT("RC_Moon"));
	Moon = NewMoon;
	if (UDirectionalLightComponent* LC = Cast<UDirectionalLightComponent>(NewMoon->GetLightComponent()))
	{
		ConfigureAtmosphereSunLight(LC, 1);
		LC->SetIntensity(0.0f);
		LC->SetLightColor(MoonColor, false);
		LC->SetCastShadows(true);
	}
}

float ARCDayNightCycle::ComputePlayerProgress() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.0f;
	}
	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
	if (!Pawn)
	{
		return 0.0f;
	}
	// Player starts at layout z=222 m (X=22200 cm), exits at z=12 m (X=1200 cm).
	return FMath::Clamp((StartX - Pawn->GetActorLocation().X) / (StartX - EndX), 0.0f, 1.0f);
}

void ARCDayNightCycle::SetForcedProgress(float InProgress)
{
	if (InProgress < 0.0f)
	{
		bForcedProgress = false;
		LastAppliedProgress = -1.0f; // force re-apply on next tick
		UE_LOG(LogRC, Log, TEXT("RCDayNightCycle: player-driven mode (progress %.2f)."), ComputePlayerProgress());
		return;
	}
	bForcedProgress = true;
	CurrentProgress = FMath::Clamp(InProgress, 0.0f, 1.0f);
	ApplyProgress(CurrentProgress);
}

void ARCDayNightCycle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Retry lookups that failed at BeginPlay (actors may stream/spawn late).
	if (!Sun.IsValid() || !SkyActor.IsValid() || !PostVolume.IsValid() || !FogActor.IsValid())
	{
		ResolveLighting();
	}
	if (!Moon.IsValid())
	{
		EnsureMoon();
	}

	const float Target = bForcedProgress ? CurrentProgress : ComputePlayerProgress();
	if (!FMath::IsNearlyEqual(Target, LastAppliedProgress, 0.0005f))
	{
		CurrentProgress = Target;
		ApplyProgress(Target);
	}
}

void ARCDayNightCycle::ApplyProgress(float Progress)
{
	LastAppliedProgress = Progress;
	const float P = FMath::Clamp(Progress, 0.0f, 1.0f);

	// ---- Sun pitch: -28 (late afternoon) -> 0 (horizon, city middle p=0.5) -> +12 ----
	const float Pitch = (P <= 0.5f)
		? FMath::Lerp(DaySunPitch, 0.0f, P / 0.5f)
		: FMath::Lerp(0.0f, NightSunPitch, (P - 0.5f) / 0.5f);

	// ---- Sun intensity: 100000 lux, smoothstep fade over p 0.35 -> 0.85 ----
	const float SunFade = Smoothstep01((0.85f - P) / 0.50f);
	const float SunLux = DaySunLux * SunFade;

	// ---- Sun colour: warms toward orange as pitch reaches the horizon ----
	const float Warmth = P <= 0.5f ? Smoothstep01(1.0f - FMath::Abs(Pitch) / 28.0f) : 1.0f;
	const FLinearColor SunColor = FMath::Lerp(DaySunColor, HorizonSunColor, Warmth);

	if (ADirectionalLight* SunPtr = Sun.Get())
	{
		SunPtr->SetActorRotation(FRotator(Pitch, SunYaw, 0.0f));
		if (ULightComponent* LC = SunPtr->GetLightComponent())
		{
			LC->SetIntensity(SunLux);
			LC->SetLightColor(SunColor, false);
		}
	}

	// ---- Moon: rises from p=0.45, full ~120 lux by p=0.85 ----
	const float MoonAlpha = Smoothstep01((P - 0.45f) / 0.40f);
	const float MoonLux = NightMoonLux * MoonAlpha;
	if (ADirectionalLight* MoonPtr = Moon.Get())
	{
		if (ULightComponent* LC = MoonPtr->GetLightComponent())
		{
			LC->SetIntensity(MoonLux);
			LC->SetLightColor(MoonColor, false);
		}
	}

	// ---- SkyLight ambient: 0.6 -> 0.10, never zero ----
	const float NightMix = Smoothstep01((P - 0.30f) / 0.70f);
	const float SkyIntensity = FMath::Lerp(DaySkyIntensity, NightSkyIntensity, NightMix);
	if (ASkyLight* SkyPtr = SkyActor.Get())
	{
		if (USkyLightComponent* SC = SkyPtr->GetLightComponent())
		{
			SC->SetIntensity(SkyIntensity);
		}
	}

	// ---- Exposure: locked EV100 10.2 (day) -> 4.6 (night); lower = brighter ----
	const float EV100 = FMath::Lerp(DayEV100, NightEV100, NightMix);
	if (APostProcessVolume* Post = PostVolume.Get())
	{
		FPostProcessSettings& S = Post->Settings;
		S.bOverride_AutoExposureMinBrightness = true;
		S.bOverride_AutoExposureMaxBrightness = true;
		S.AutoExposureMinBrightness = EV100;
		S.AutoExposureMaxBrightness = EV100;
	}

	// ---- Fog: slightly denser and cool blue at night ----
	if (AExponentialHeightFog* FogPtr = FogActor.Get())
	{
		if (UExponentialHeightFogComponent* FC = FogPtr->FindComponentByClass<UExponentialHeightFogComponent>())
		{
			FC->SetFogDensity(FMath::Lerp(DayFogDensity, NightFogDensity, NightMix));
			// Fog colour property name differs across UE5 versions
			// (FogInscatteringLuminance vs FogInscatteringColor): reflect.
			const FLinearColor FogColor = FMath::Lerp(DayFogColor, NightFogColor, NightMix);
			bool bSetFogColor = false;
			if (FStructProperty* LuminanceProp = FindFProperty<FStructProperty>(
				UExponentialHeightFogComponent::StaticClass(), TEXT("FogInscatteringLuminance")))
			{
				if (LuminanceProp->Struct == TBaseStructure<FLinearColor>::Get())
				{
					*LuminanceProp->ContainerPtrToValuePtr<FLinearColor>(FC) = FogColor;
					bSetFogColor = true;
				}
			}
			if (!bSetFogColor)
			{
				if (FStructProperty* P2 = FindFProperty<FStructProperty>(
					UExponentialHeightFogComponent::StaticClass(), TEXT("FogInscatteringColor")))
				{
					if (P2->Struct == TBaseStructure<FLinearColor>::Get())
					{
						*P2->ContainerPtrToValuePtr<FLinearColor>(FC) = FogColor;
						bSetFogColor = true;
					}
				}
			}
			if (!bSetFogColor && !bWarnedMissing)
			{
				bWarnedMissing = true;
				UE_LOG(LogRC, Warning, TEXT("RCDayNightCycle: fog colour property not found; fog tint skipped."));
			}
		}
	}

	UE_LOG(LogRC, VeryVerbose,
		TEXT("RCDayNightCycle: p=%.2f sunPitch=%.1f sunLux=%.0f moonLux=%.1f sky=%.2f EV100=%.2f"),
		P, Pitch, SunLux, MoonLux, SkyIntensity, EV100);
}

// ----------------------------------------------------------------------------
// Console command: rc.night <0..1> (or -1 / no args)
// ----------------------------------------------------------------------------
static void RCRunNight(const TArray<FString>& Args)
{
	if (GEngine == nullptr)
	{
		return;
	}
	for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
	{
		UWorld* World = Ctx.World();
		if (World == nullptr || (Ctx.WorldType != EWorldType::Game && Ctx.WorldType != EWorldType::PIE))
		{
			continue;
		}
		ARCDayNightCycle* Cycle = FindCycle(World);
		if (!Cycle)
		{
			UE_LOG(LogRC, Warning, TEXT("rc.night: no RCDayNightCycle in this world yet."));
			return;
		}
		float Value = -1.0f;
		if (Args.Num() > 0 && Args[0].TrimStartAndEnd().Len() > 0)
		{
			Value = FCString::Atof(*Args[0]);
		}
		else
		{
			UE_LOG(LogRC, Log, TEXT("rc.night: current progress %.2f (usage: rc.night <0..1> | rc.night -1)."), Cycle->GetProgress());
			return;
		}
		Cycle->SetForcedProgress(Value);
		UE_LOG(LogRC, Log, TEXT("rc.night %.2f -> progress %.2f%s"), Value, Cycle->GetProgress(),
			Value < 0.0f ? TEXT(" (player-driven)") : TEXT(""));
		return;
	}
}

static FAutoConsoleCommand RCRunNightCommand(
	TEXT("rc.night"),
	TEXT("Force day/night progress: rc.night <0..1> (-1 = player-driven)."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&RCRunNight));
