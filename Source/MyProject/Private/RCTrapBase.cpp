// Ruined City -- trap base implementation (Stage 4, solo-authored).
#include "RCTrapBase.h"

#include "RC.h"
#include "RCCompanionCharacter.h"
#include "RCCoachDirector.h"
#include "RCNoiseSubsystem.h"
#include "RCNoiseTypes.h"
#include "RCProceduralAudio.h"
#include "RCZombieCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

ARCTrapBase::ARCTrapBase()
{
	PrimaryActorTick.bCanEverTick = true;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);
	TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);

	TelegraphLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("TelegraphLight"));
	TelegraphLight->SetupAttachment(TriggerBox);
	TelegraphLight->SetRelativeLocation(FVector(0.0f, 0.0f, 200.0f));
	TelegraphLight->SetLightColor(FLinearColor(1.0f, 0.1f, 0.05f));
	TelegraphLight->SetIntensity(0.0f);
	TelegraphLight->SetAttenuationRadius(1500.0f);

	TelegraphLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("TelegraphLabel"));
	TelegraphLabel->SetupAttachment(TriggerBox);
	TelegraphLabel->SetRelativeLocation(FVector(0.0f, 0.0f, 320.0f));
	TelegraphLabel->SetWorldSize(45.0f);
	TelegraphLabel->SetTextRenderColor(FColor(255, 60, 40));
	TelegraphLabel->SetVisibility(false);
}

void ARCTrapBase::BeginPlay()
{
	Super::BeginPlay();
	const float HalfCm = FMath::Max(50.0f, TriggerRadiusM * 100.0f);
	TriggerBox->SetBoxExtent(FVector(HalfCm, HalfCm, 200.0f));
	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ARCTrapBase::HandleOverlap);
}

void ARCTrapBase::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
	const FHitResult& SweepResult)
{
	(void)OverlappedComponent;
	(void)OtherComp;
	(void)OtherBodyIndex;
	(void)bFromSweep;
	(void)SweepResult;
	if (TrapState != ERCTrapState::Idle || !IsValid(OtherActor))
	{
		return;
	}
	// Pawns only (player, companions, zombies); corpses have no pawn collision.
	if (!OtherActor->IsA(APawn::StaticClass()))
	{
		return;
	}
	if (!ShouldTripFor(OtherActor))
	{
		return;
	}
	EnterTelegraph();
}

void ARCTrapBase::EnterTelegraph()
{
	TrapState = ERCTrapState::Telegraph;
	StateTimer = TelegraphS;
	StartTelegraph();
	if (!CoachEvent.IsNone())
	{
		if (AActor* Coach = UGameplayStatics::GetActorOfClass(this, ARCCoachDirector::StaticClass()))
		{
			Cast<ARCCoachDirector>(Coach)->FireCoachEvent(CoachEvent);
		}
	}
	UE_LOG(LogRC, Log, TEXT("Trap %s telegraphing (%.2fs)."), *TrapId.ToString(), TelegraphS);
}

void ARCTrapBase::StartTelegraph()
{
	TelegraphLabel->SetText(FText::FromString(GetTelegraphText()));
	TelegraphLabel->SetVisibility(true);
	// Face the player so the warning reads from any angle.
	if (APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		const FVector ToPlayer = Player->GetActorLocation() - TelegraphLabel->GetComponentLocation();
		if (!ToPlayer.IsNearlyZero())
		{
			TelegraphLabel->SetWorldRotation(ToPlayer.Rotation());
		}
	}
}

FString ARCTrapBase::GetTelegraphText() const
{
	switch (Kind)
	{
	case ERCTrapKind::CollapseSlab: return TEXT("! SLAB !");
	case ERCTrapKind::GasPocket:    return TEXT("! GAS !");
	case ERCTrapKind::GlassField:   return TEXT("! GLASS !");
	case ERCTrapKind::CanalElectric: return TEXT("! LIVE RAIL !");
	case ERCTrapKind::Tripwire:     return TEXT("! WIRE !");
	case ERCTrapKind::CraneLoad:    return TEXT("! CRANE !");
	case ERCTrapKind::SniperNest:   return TEXT("! SNIPER !");
	default:                        return TEXT("! TRAP !");
	}
}

void ARCTrapBase::UpdateTelegraphVisual(float Alpha)
{
	// Ramp 0->1: light swells as the window closes (fair warning made visible).
	TelegraphLight->SetIntensity(200.0f + Alpha * 1800.0f);
}

void ARCTrapBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (TrapState == ERCTrapState::Telegraph)
	{
		StateTimer -= DeltaTime;
		const float Alpha = TelegraphS > 0.0f
			? FMath::Clamp(1.0f - StateTimer / TelegraphS, 0.0f, 1.0f)
			: 1.0f;
		UpdateTelegraphVisual(Alpha);
		if (StateTimer <= 0.0f)
		{
			TrapState = ERCTrapState::Firing;
			FireTrap();
			TelegraphLight->SetIntensity(0.0f);
			TelegraphLabel->SetVisibility(false);
			if (bOneShot)
			{
				TrapState = ERCTrapState::Spent;
			}
			else
			{
				TrapState = ERCTrapState::Spent; // Reset via timer below.
				StateTimer = ResetDelayS;
			}
		}
	}
	else if (TrapState == ERCTrapState::Spent && !bOneShot)
	{
		StateTimer -= DeltaTime;
		if (StateTimer <= 0.0f)
		{
			TrapState = ERCTrapState::Idle;
		}
	}
}

void ARCTrapBase::CollectVictims(TArray<AActor*>& OutVictims) const
{
	OutVictims.Reset();
	const FVector Origin = GetActorLocation();
	const float KillCm = KillRadiusM * 100.0f;
	auto TryAdd = [&](AActor* A)
	{
		if (IsValid(A) && FVector::Dist(A->GetActorLocation(), Origin) <= KillCm)
		{
			OutVictims.Add(A);
		}
	};
	TryAdd(UGameplayStatics::GetPlayerPawn(const_cast<ARCTrapBase*>(this), 0));
	TArray<AActor*> Found;
	UGameplayStatics::GetAllActorsOfClass(const_cast<ARCTrapBase*>(this),
		ARCCompanionCharacter::StaticClass(), Found);
	for (AActor* A : Found)
	{
		TryAdd(A);
	}
	UGameplayStatics::GetAllActorsOfClass(const_cast<ARCTrapBase*>(this),
		ARCZombieCharacter::StaticClass(), Found);
	for (AActor* A : Found)
	{
		// Live zombies only: corpses are ragdolls, not pawns-in-play.
		if (ARCZombieCharacter* Z = Cast<ARCZombieCharacter>(A))
		{
			if (!Z->IsDead())
			{
				TryAdd(A);
			}
		}
	}
}

void ARCTrapBase::KillVictim(AActor* Victim) const
{
	if (!IsValid(Victim))
	{
		return;
	}
	// Frozen contract: instant kills go through plain TakeDamage(999).
	// DamageCauser = this trap (death school reads CauseTag off it).
	FDamageEvent DamageEvent;
	Victim->TakeDamage(999.0f, DamageEvent, nullptr, const_cast<ARCTrapBase*>(this));
}

void ARCTrapBase::FireTrap()
{
	TArray<AActor*> Victims;
	CollectVictims(Victims);
	for (AActor* V : Victims)
	{
		KillVictim(V);
	}
	if (URCNoiseSubsystem* Noise = GetWorld()->GetSubsystem<URCNoiseSubsystem>())
	{
		Noise->EmitNoise(GetActorLocation(), FireNoiseRadiusM, 1.0f, ERCNoiseSource::Trap);
	}
	if (URCProceduralAudio* Audio = GetWorld()->GetSubsystem<URCProceduralAudio>())
	{
		Audio->PlayTrapSound(Kind, GetActorLocation());
	}
	UE_LOG(LogRC, Log, TEXT("Trap %s fired (%d victims)."), *TrapId.ToString(), Victims.Num());
}

bool ARCTrapBase::TryDisarm()
{
	return false; // Base traps are not disarmable; tripwire overrides.
}

bool ARCTrapBase::ShouldTripFor(AActor* OtherActor) const
{
	// Only the player squad TRIPS traps: zombies spawning inside a trigger
	// must not pre-fire it (soak bug: B3 horde rang the glass at frame 12).
	// The blast itself still catches everyone in the kill zone.
	if (!IsValid(OtherActor))
	{
		return false;
	}
	if (OtherActor == UGameplayStatics::GetPlayerPawn(const_cast<ARCTrapBase*>(this), 0))
	{
		return true;
	}
	return OtherActor->IsA(ARCCompanionCharacter::StaticClass());
}

void ARCTrapBase::SetDisarmed()
{
	TrapState = ERCTrapState::Disarmed;
	TelegraphLight->SetIntensity(0.0f);
	TelegraphLabel->SetVisibility(false);
}

bool ARCTrapBase::IsActorInside(AActor* Actor) const
{
	if (!IsValid(Actor) || TriggerBox == nullptr)
	{
		return false;
	}
	return TriggerBox->IsOverlappingActor(Actor);
}

void ARCTrapBase::ForceFire()
{
	if (TrapState == ERCTrapState::Spent || TrapState == ERCTrapState::Disarmed)
	{
		return;
	}
	TrapState = ERCTrapState::Firing;
	FireTrap();
	TrapState = ERCTrapState::Spent;
}
