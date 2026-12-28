// Ruined City Level 1 -- S2 zombie core implementation.
// UE 5.9 APIs used (all web-verified): AActor::TakeDamage override signature,
// UGameplayStatics::ApplyDamage, APawn::DetachFromControllerPendingDestroy,
// UCharacterMovementComponent::DisableMovement/StopMovementImmediately,
// USkeletalMeshComponent::SetSkeletalMesh/SetAnimInstanceClass/
// SetAllBodiesSimulatePhysics/SetSimulatePhysics/AddImpulseAtLocation,
// UMeshComponent::CreateAndSetMaterialInstanceDynamic,
// ConstructorHelpers::FObjectFinder<USkeletalMesh>, AActor::SetLifeSpan,
// AActor::GetWorldTimerManager, FPointDamageEvent::ClassID.
#include "RCZombieCharacter.h"

#include "URCBalanceData.h"
#include "RC.h"
#include "RCZombieAIController.h"
#include "RCZombieSpawner.h"
#include "RCAntiStuckComponent.h"
#include "RCAmmoPickup.h"
#include "RCGameAudio.h"
#include "Perception/AISense_Damage.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SphereComponent.h"
#include "NavigationSystem.h"
#include "Animation/AnimationAsset.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"


ARCZombieCharacter::ARCZombieCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// Body: 34 cm radius capsule, 176 cm tall (matches RCPlayerCharacter).
	// Shape per kind comes from GetKindCapsuleSize (SetKind applies it).
	float CapsuleRadius = 34.0f;
	float CapsuleHalfHeight = 88.0f;
	GetKindCapsuleSize(EZombieKind::Walker, CapsuleRadius, CapsuleHalfHeight);
	GetCapsuleComponent()->InitCapsuleSize(CapsuleRadius, CapsuleHalfHeight);

	// Movement integrity: the body capsule MUST block world geometry, so
	// CharacterMovement's swept moves can never pass a wall. Stated explicitly
	// (the Pawn profile already does this) so a Blueprint override cannot
	// silently drop it.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);

	// Wolf-only head blocker: a vertical capsule cannot cover a horizontal
	// quadruped's snout, so the head gets its own WorldStatic blocker sphere.
	// Query-only, no overlap events, ignores pawns/visibility, never touches nav.
	HeadBlocker = CreateDefaultSubobject<USphereComponent>(TEXT("WolfHeadBlocker"));
	HeadBlocker->SetupAttachment(GetCapsuleComponent());
	HeadBlocker->InitSphereRadius(WolfHeadBlockerRadiusCm);
	HeadBlocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HeadBlocker->SetCollisionObjectType(ECC_WorldDynamic);
	HeadBlocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	HeadBlocker->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	HeadBlocker->SetGenerateOverlapEvents(false);
	HeadBlocker->SetCanEverAffectNavigation(false);
	HeadBlocker->SetRelativeLocation(FVector(WolfHeadBlockerForwardCm, 0.0f, WolfHeadBlockerUpCm));
	// Off until SetKind says the pawn is a wolf.
	HeadBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// AI-driven: no controller yaw, face movement direction instead.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.0f, 360.0f, 0.0f);
	Move->NavAgentProps.bCanCrouch = false;
	// PRD wander default (cm/s); ApplyLocomotionSpeed refreshes from balance.
	Move->MaxWalkSpeed = 110.0f;

	// CharacterMesh profile blocks weapon/visibility traces so shots connect.
	GetMesh()->SetCollisionProfileName(FName(TEXT("CharacterMesh")));
	GetMesh()->SetRelativeLocationAndRotation(
		FVector(0.0f, 0.0f, -88.0f), FRotator(0.0f, -90.0f, 0.0f));

	// Greybox visual: load the in-project mannequin into THE swap var.
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> GreyboxMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	if (GreyboxMesh.Succeeded())
	{
		ZombieMesh = GreyboxMesh.Object;
		GetMesh()->SetSkeletalMesh(ZombieMesh);
	}
	else
	{
		UE_LOG(LogRC, Warning, TEXT("ARCZombieCharacter: greybox mannequin mesh not found; set ZombieMesh."));
	}

	// Spawner assigns ARCZombieAIController (brain-owned class); possession is
	// automatic at spawn. No brain header is included here by design.
	AIControllerClass = ARCZombieAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::Spawned;

	// S2 senses-sync: anti-stuck steering (brain feeds SetChasing in Chase).
	AntiStuck = CreateDefaultSubobject<URCAntiStuckComponent>(TEXT("AntiStuck"));
}

void ARCZombieCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Sync HP to the placed kind and speeds to the CSV-tuned balance data.
	SetKind(ZombieKind);
	ApplyLocomotionSpeed(ERCZombieGait::Wander);
	UpdateHeadBlockerForKind();

	// The swap var wins: re-apply in case a Blueprint changed it post-construct.
	if (ZombieMesh != nullptr)
	{
		GetMesh()->SetSkeletalMesh(ZombieMesh);
	}
	if (ZombieAnimClass != nullptr)
	{
		GetMesh()->SetAnimInstanceClass(ZombieAnimClass);
	}
	ApplyTint();
	SetupImportedZombieVisuals();
	ScheduleNextGroan();
}

void ARCZombieCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearAttackTimers();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GroanHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void ARCZombieCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateImportedZombieVisual(DeltaSeconds);
}

float ARCZombieCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	if (bDead || DamageAmount <= 0.0f)
	{
		return 0.0f;
	}

	const float ActualDamage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	Health = FMath::Max(0.0f, Health - ActualDamage);
	OnHealthChanged.Broadcast(Health, MaxHealth);
	// S2 brain contract: feed the damage sense (location aggro for mates).
	UAISense_Damage::ReportDamageEvent(GetWorld(), this, EventInstigator, ActualDamage, GetActorLocation(), GetActorLocation());

	if (Health <= 0.0f)
	{
		Die(EventInstigator, DamageCauser, DamageEvent);
		return ActualDamage;
	}

	// Non-lethal hit: direction from causer (or shot direction for point hits).
	FVector HitDir = -GetActorForwardVector();
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		if (!PointEvent.ShotDirection.IsNearlyZero())
		{
			HitDir = PointEvent.ShotDirection.GetSafeNormal();
		}
	}
	else if (IsValid(DamageCauser))
	{
		HitDir = (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal();
	}
	OnHitReact.Broadcast(HitDir);
	PlayHitReact(HitDir); // S5 anim hook (base C++ intentionally empty).
	EmitZombieSound(EZombieSoundKind::Hit);
	return ActualDamage;
}

float ARCZombieCharacter::GetKindMaxHealth(EZombieKind Kind)
{
	// Stage-2 frozen pools: base 50, kinds 42/50/65; Wolf is frail-fast (42).
	switch (Kind)
	{
	case EZombieKind::Runner: return 42.0f;
	case EZombieKind::Brute: return 65.0f;
	case EZombieKind::Wolf: return 42.0f;
	case EZombieKind::Walker:
	default: return 50.0f;
	}
}

void ARCZombieCharacter::GetKindCapsuleSize(EZombieKind Kind, float& OutRadiusCm, float& OutHalfHeightCm)
{
	// Humanoids: 34 cm radius / 176 cm tall -- matches RCPlayerCharacter and the
	// scaled mannequin torso (torso/head fully inside; hands may clip slightly,
	// which is acceptable per the quadruped-collider trade-off).
	// Wolf: horizontal quadruped. The capsule covers the BODY CORE only (34 cm
	// radius keeps the 68 cm diameter comfortably inside the 1.5-2 m city
	// doorways) and the low 55 cm half-height matches the shoulder profile.
	// The head is covered by HeadBlocker, not by widening this capsule.
	OutRadiusCm = 34.0f;
	OutHalfHeightCm = (Kind == EZombieKind::Wolf) ? 55.0f : 88.0f;
}

void ARCZombieCharacter::UpdateHeadBlockerForKind()
{
	if (!HeadBlocker)
	{
		return;
	}
	const bool bWolf = (ZombieKind == EZombieKind::Wolf) && !bDead;
	HeadBlocker->SetRelativeLocation(
		FVector(WolfHeadBlockerForwardCm, 0.0f, WolfHeadBlockerUpCm));
	HeadBlocker->SetCollisionEnabled(
		bWolf ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void ARCZombieCharacter::SetKind(EZombieKind NewKind)
{
	ZombieKind = NewKind;
	MaxHealth = GetKindMaxHealth(NewKind);
	if (!bDead)
	{
		Health = MaxHealth;
		OnHealthChanged.Broadcast(Health, MaxHealth);
	}
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		float RadiusCm = 34.0f;
		float HalfHeightCm = 88.0f;
		GetKindCapsuleSize(NewKind, RadiusCm, HalfHeightCm);
		Capsule->SetCapsuleSize(RadiusCm, HalfHeightCm);
	}
	UpdateHeadBlockerForKind();
	if (HasActorBegunPlay())
	{
		SetupImportedZombieVisuals();
	}
}

bool ARCZombieCharacter::ValidateSpawnLocation(UWorld* World, const FVector& CandidateUE,
	EZombieKind Kind, FVector& OutValidatedLocation, const FString& LogKey)
{
	// Shared by every zombie spawn path (URCZombieSpawner scatter/home spawns and
	// ARCSpawnDirector defense waves). Two independent gates, both required:
	//   1. navmesh projection with a sane-delta rule (ProjectPointToNavigation
	//      returns the CLOSEST navmesh point even for far-off input, so the raw
	//      point is never trusted and a big jump means the raw point was
	//      off-nav / inside geometry),
	//   2. capsule overlap against WorldStatic using the kind's own capsule
	//      size (the "don't spawn inside rocks" pattern).
	// Nearby candidates are tried in a small ring before giving up.
	float RadiusCm = 34.0f;
	float HalfHeightCm = 88.0f;
	GetKindCapsuleSize(Kind, RadiusCm, HalfHeightCm);

	if (!World)
	{
		OutValidatedLocation = CandidateUE;
		return false;
	}

	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World);
	const FVector Extent(300.0f, 300.0f, 300.0f);
	// A projection that moves the point farther than this means the raw input
	// was off-navmesh (inside/behind geometry) -> reject that candidate.
	const float MaxNavDeltaCm = 150.0f;
	// Vertical band for the nav projection: a hit from another storey is a
	// rejection, not a snap.
	const float MaxNavDeltaZCm = 200.0f;
	// Ring of nearby fallbacks, in cm.
	static const float RingOffsetsCm[] = { 0.0f, 60.0f, 120.0f, 200.0f, 320.0f };
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(RadiusCm, HalfHeightCm);

	for (const float RingCm : RingOffsetsCm)
	{
		// Deterministic 8-direction ring so a rejected spot is nudged, not rerolled.
		const int32 Directions = (RingCm <= 0.0f) ? 1 : 8;
		for (int32 Dir = 0; Dir < Directions; ++Dir)
		{
			const float Angle = (2.0f * PI * (float)Dir) / (float)Directions;
			const FVector Offset(FMath::Cos(Angle) * RingCm, FMath::Sin(Angle) * RingCm, 0.0f);
			FVector Candidate = CandidateUE + Offset;

			// Gate 1: navmesh projection with the sane-delta rule.
			if (NavSys)
			{
				FNavLocation Projected;
				if (!NavSys->ProjectPointToNavigation(Candidate + FVector(0.0f, 0.0f, 50.0f),
					Projected, Extent))
				{
					continue; // No navmesh within the generous extent: reject.
				}
				if (FVector::Dist2D(Projected.Location, Candidate) > MaxNavDeltaCm)
				{
					continue; // Projection jumped far: raw point was off-nav.
				}
				// A projection from a different storey means the candidate is not
				// standing where the navmesh is: reject rather than snap floors.
				if (FMath::Abs(Projected.Location.Z - Candidate.Z) > MaxNavDeltaZCm)
				{
					continue;
				}
				// Consume XY only: the caller already lifted Candidate above its
				// traced ground (spawn lift), and the navmesh Z would strip that
				// lift and sink the capsule into the floor.
				Candidate = FVector(Projected.Location.X, Projected.Location.Y, Candidate.Z);
			}

			// Gate 2: capsule overlap against blocking world-static geometry.
			FCollisionQueryParams Params(FName(TEXT("RCZombieSpawnCheck")), false);
			if (World->OverlapBlockingTestByChannel(Candidate, FQuat::Identity,
				ECC_WorldStatic, Shape, Params))
			{
				continue; // Inside a wall/rock/floor: try the next candidate.
			}
			OutValidatedLocation = Candidate;
			return true;
		}
	}

	// Every candidate failed: the caller must skip this spawn. Logged once per
	// horde/caller key so a bad row cannot flood the log every spawn tick.
	if (!LogKey.IsEmpty())
	{
		static TSet<FString> LoggedFailureKeys;
		if (!LoggedFailureKeys.Contains(LogKey))
		{
			LoggedFailureKeys.Add(LogKey);
			UE_LOG(LogRC, Warning,
				TEXT("ARCZombieCharacter: spawn validation failed for %s at %s (kind %d); spawn skipped (logged once)."),
				*LogKey, *CandidateUE.ToString(), static_cast<int32>(Kind));
		}
	}
	OutValidatedLocation = CandidateUE;
	return false;
}

URCBalanceData* ARCZombieCharacter::GetBalance() const
{
	// URCBalanceData::Get never returns null (falls back to class default),
	// but every caller below still guards for standalone/editor preview use.
	return URCBalanceData::Get(GetWorld());
}

float ARCZombieCharacter::GetWanderSpeedMps() const
{
	if (URCBalanceData* B = GetBalance())
	{
		return B->ZombieWanderSpeed;
	}
	return 1.1f;
}

float ARCZombieCharacter::GetInvestigateSpeedMps() const
{
	if (URCBalanceData* B = GetBalance())
	{
		return B->ZombieInvestigateSpeed;
	}
	return 2.2f;
}

float ARCZombieCharacter::GetChaseSpeedMps() const
{
	if (URCBalanceData* B = GetBalance())
	{
		return ZombieKind == EZombieKind::Wolf ? B->WolfChaseSpeed : B->ZombieChaseSpeed;
	}
	return ZombieKind == EZombieKind::Wolf ? 12.0f : 3.1f;
}

float ARCZombieCharacter::GetAttackRangeM() const
{
	if (URCBalanceData* B = GetBalance())
	{
		return B->ZombieAttackRange;
	}
	return 1.8f;
}

float ARCZombieCharacter::GetAttackDamage() const
{
	if (URCBalanceData* B = GetBalance())
	{
		return B->ZombieAttackDamage;
	}
	return 25.0f;
}

float ARCZombieCharacter::GetAttackCooldown() const
{
	if (URCBalanceData* B = GetBalance())
	{
		return B->ZombieAttackCooldown;
	}
	return 1.2f;
}

void ARCZombieCharacter::ApplyLocomotionSpeed(ERCZombieGait Gait)
{
	CurrentGait = Gait;
	float SpeedMps = GetWanderSpeedMps();
	switch (Gait)
	{
	case ERCZombieGait::Investigate: SpeedMps = GetInvestigateSpeedMps(); break;
	case ERCZombieGait::Chase: SpeedMps = GetChaseSpeedMps(); break;
	case ERCZombieGait::Wander:
	default: break;
	}
	GetCharacterMovement()->MaxWalkSpeed = FMath::Max(1.0f, SpeedMps * 100.0f);
	if (ZombieKind == EZombieKind::Wolf)
	{
		UE_LOG(LogRC, Log, TEXT("WolfSpeed: gait=%d maxwalk=%.0f cm/s"),
			static_cast<int32>(Gait), GetCharacterMovement()->MaxWalkSpeed);
	}
}

float ARCZombieCharacter::GetSurfaceDistanceToM(const AActor* Target) const
{
	if (!IsValid(Target))
	{
		return BIG_NUMBER / 100.0f;
	}
	const float Center2D = FVector::Dist2D(GetActorLocation(), Target->GetActorLocation());
	float MyR = 34.0f;
	if (const UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		MyR = Capsule->GetScaledCapsuleRadius();
	}
	float OtherR = 34.0f;
	if (const ACharacter* OtherChar = Cast<ACharacter>(Target))
	{
		if (const UCapsuleComponent* OtherCapsule = OtherChar->GetCapsuleComponent())
		{
			OtherR = OtherCapsule->GetScaledCapsuleRadius();
		}
	}
	return FMath::Max(0.0f, (Center2D - MyR - OtherR) / 100.0f);
}

bool ARCZombieCharacter::IsAttackOnCooldown() const
{
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.0f;
	return (Now - LastAttackTime) < GetAttackCooldown();
}

bool ARCZombieCharacter::CanAttack(const AActor* Target) const
{
	if (bDead || bIsAttacking || !IsValid(Target) || Target == this)
	{
		return false;
	}
	if (IsAttackOnCooldown())
	{
		return false;
	}
	return GetSurfaceDistanceToM(Target) <= GetAttackRangeM();
}

bool ARCZombieCharacter::TryStartAttack(AActor* Target)
{
	if (!CanAttack(Target))
	{
		return false;
	}
	bIsAttacking = true;
	AttackPatternIndex = (AttackPatternIndex + 1) % 3;
	OnAttackStarted.Broadcast(Target);
	EmitZombieSound(EZombieSoundKind::Attack);
	StartRetargetedAttackVisuals();

	// Timing windows: windup (telegraph) -> strike (range re-check + damage)
	// -> recover (commit). Windup + recover (0.6 s) fits inside the 1.2 s
	// strike-to-strike cooldown, so the cooldown governs sustained DPS.
	FTimerDelegate StrikeDelegate;
	StrikeDelegate.BindUObject(this, &ARCZombieCharacter::PerformMeleeStrike,
		TWeakObjectPtr<AActor>(Target));
	GetWorldTimerManager().SetTimer(AttackWindupHandle, StrikeDelegate,
		FMath::Max(0.01f, AttackWindupTime), false);
	return true;
}

void ARCZombieCharacter::PerformMeleeStrike(TWeakObjectPtr<AActor> WeakTarget)
{
	AttackWindupHandle.Invalidate();
	if (bDead)
	{
		bIsAttacking = false;
		return;
	}
	AActor* Target = WeakTarget.Get();
	const float ReachM = GetAttackRangeM() + FMath::Max(0.0f, StrikeForgivenessM);
	const bool bHit = IsValid(Target) && Target != this
		&& GetSurfaceDistanceToM(Target) <= ReachM;
	if (bHit)
	{
		UGameplayStatics::ApplyDamage(Target, GetAttackDamage(), GetController(),
			this, UDamageType::StaticClass());
	}
	OnMeleeStrike.Broadcast(Target, bHit);

	UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.0f;
	LastAttackTime = Now; // Cooldown runs strike-to-strike.

	FTimerDelegate RecoverDelegate;
	RecoverDelegate.BindUObject(this, &ARCZombieCharacter::FinishAttack);
	GetWorldTimerManager().SetTimer(AttackRecoverHandle, RecoverDelegate,
		FMath::Max(0.01f, AttackRecoverTime), false);
}

void ARCZombieCharacter::FinishAttack()
{
	AttackRecoverHandle.Invalidate();
	StopRetargetedAttackVisuals();
	bIsAttacking = false;
}

void ARCZombieCharacter::StopAttack()
{
	ClearAttackTimers();
	StopRetargetedAttackVisuals();
	bIsAttacking = false;
}

void ARCZombieCharacter::ClearAttackTimers()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		Timers.ClearTimer(AttackWindupHandle);
		Timers.ClearTimer(AttackRecoverHandle);
	}
	else
	{
		AttackWindupHandle.Invalidate();
		AttackRecoverHandle.Invalidate();
	}
}

void ARCZombieCharacter::Die(AController* Killer, AActor* DamageCauser, const FDamageEvent& DamageEvent)
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	StopAttack();
	StopRetargetedRunVisuals();
	// Corpse collapse setup: the body tips away from the killing blow and the
	// collapse runs once, then freezes (see ApplyCorpsePose / SettleCorpse).
	bCorpseSettled = false;
	bCorpseFallsForward = false;
	CorpseFallSide = 0.0f;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GroanHandle);
		// Spawner contract: report before ragdoll so HUD counts stay exact
		// (persisted corpses never fire OnDestroyed).
		if (URCZombieSpawner* Spawner = World->GetSubsystem<URCZombieSpawner>())
		{
			Spawner->NotifyZombieKilled(this);
		}
	}

	// Sever the brain first so no further steering fights the corpse.
	DetachFromControllerPendingDestroy();
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->StopMovementImmediately();
		Move->DisableMovement();
	}

	// Resolve the death impulse BEFORE changing collision (uses hit data).
	FVector Impulse = FVector::ZeroVector;
	FVector ImpulsePoint = GetActorLocation();
	bool bHasImpulse = false;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		ImpulsePoint = PointEvent.HitInfo.ImpactPoint;
		if (!PointEvent.ShotDirection.IsNearlyZero())
		{
			Impulse = PointEvent.ShotDirection.GetSafeNormal() * 350.0f * DeathImpulseScale;
			bHasImpulse = true;
		}
	}
	else if (IsValid(DamageCauser))
	{
		const FVector Away = GetActorLocation() - DamageCauser->GetActorLocation();
		if (!Away.IsNearlyZero())
		{
			Impulse = Away.GetSafeNormal() * 250.0f * DeathImpulseScale;
			bHasImpulse = true;
		}
	}

	// Collapse direction for the procedural humanoid corpse: use the incoming
	// blow to pick which way the body tips (backward by default, face-down when
	// the shot came from behind), plus a deterministic side so no two corpses
	// crumple identically.
	if (bHasImpulse)
	{
		const FVector LocalPush = GetActorTransform().InverseTransformVectorNoScale(Impulse);
		bCorpseFallsForward = LocalPush.X > 0.0f;
		CorpseFallSide = LocalPush.Y >= 0.0f ? 1.0f : -1.0f;
	}
	else
	{
		CorpseFallSide = FMath::RandBool() ? 1.0f : -1.0f;
	}

	// Collision off: a corpse never blocks movement, never trips the player and
	// never keeps the wolf head blocker live.
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	}
	// The wolf head blocker is a live-pawn wall guard only: a corpse must not
	// keep blocking world geometry.
	if (HeadBlocker)
	{
		HeadBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (bImportedVisualsReady)
	{
		DeathVisualTimer = 0.0f;
		if (bImportedVisualIsWolf && ImportedAttackMeshes.IsValidIndex(0) && IsValid(ImportedAttackMeshes[0]))
		{
			USkeletalMeshComponent* WolfMesh = ImportedAttackMeshes[0];
			// Freeze the looping clip first so it cannot fight the ragdoll.
			WolfMesh->Stop();
			WolfMesh->SetCollisionProfileName(FName(TEXT("Ragdoll")));
			WolfMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			if (WolfMesh->GetPhysicsAsset() != nullptr)
			{
				WolfMesh->SetAllBodiesSimulatePhysics(true);
				WolfMesh->SetSimulatePhysics(true);
				WolfMesh->WakeAllRigidBodies();
				if (bHasImpulse)
				{
					WolfMesh->AddImpulseAtLocation(Impulse, ImpulsePoint);
				}
			}
			else if (UWorld* World = GetWorld())
			{
				// No physics asset: a mid-lunge kill otherwise leaves the
				// frozen corpse levitating. Drop the wolf's own visual
				// component (the tick only rewrites ImportedVisualMeshes,
				// never this one) until its bounds bottom rests on the
				// floor under it.
				const FVector W = WolfMesh->GetComponentLocation();
				FHitResult Floor;
				if (World->LineTraceSingleByChannel(Floor,
					W + FVector(0.0f, 0.0f, 400.0f),
					W - FVector(0.0f, 0.0f, 2500.0f), ECC_Visibility))
				{
					const float Bottom = W.Z - WolfMesh->Bounds.BoxExtent.Z;
					const float Sink = Bottom - Floor.ImpactPoint.Z;
					if (Sink > 1.0f)
					{
						WolfMesh->AddWorldOffset(FVector(0.0f, 0.0f, -Sink));
					}
				}
			}
			// Freeze the wolf's animation state at the frame it died on: the
			// corpse must never resume the looping run/idle clip (that is the
			// quadruped equivalent of the arms-up frozen pose). When the mesh is
			// not simulating physics the component can stop ticking entirely.
			WolfMesh->SetPlayRate(0.0f);
			if (WolfMesh->GetPhysicsAsset() == nullptr)
			{
				WolfMesh->SetComponentTickEnabled(false);
			}
			// Wolves render through AttackMeshes directly — hide the unused
			// poseable duplicate so a frozen copy can't float beside the
			// corpse.
			if (ImportedVisualMeshes.IsValidIndex(0) &&
				IsValid(ImportedVisualMeshes[0]))
			{
				ImportedVisualMeshes[0]->SetVisibility(false);
			}
		}
	}
	else if (USkeletalMeshComponent* Body = GetMesh())
	{
		Body->SetCollisionProfileName(FName(TEXT("Ragdoll")));
		if (Body->GetPhysicsAsset() != nullptr)
		{
			Body->SetAllBodiesSimulatePhysics(true);
			Body->SetSimulatePhysics(true);
			Body->WakeAllRigidBodies();
			if (bHasImpulse)
			{
				Body->AddImpulseAtLocation(Impulse, ImpulsePoint);
			}
		}
		else
		{
			// Greybox mesh without a physics asset: leave the posed body in
			// place (non-blocking). The licensed import ships a physics asset.
			UE_LOG(LogRC, Warning, TEXT("ARCZombieCharacter %s died without a physics asset; corpse stays posed."),
				*GetName());
		}
	}

	// Corpse policy: persist, or clean up after CorpseLifeSpan.
	if (!bPersistCorpse)
	{
		SetLifeSpan(FMath::Max(1.0f, CorpseLifeSpan));
	}

	OnZombieDied.Broadcast(this, Killer, DamageCauser);
	EmitZombieSound(EZombieSoundKind::Death);

	// Ammo drop: glowing orb at the corpse; player overlap grants a magazine.
	if (UWorld* World = GetWorld())
	{
		const FVector DropLoc = GetActorLocation() + FVector(0.0f, 0.0f, 30.0f);
		World->SpawnActor<ARCAmmoPickup>(DropLoc, FRotator::ZeroRotator);
	}
}

void ARCZombieCharacter::ApplyTint()
{
	USkeletalMeshComponent* Body = GetMesh();
	if (Body == nullptr || TintParameterName.IsNone())
	{
		return;
	}
	if (Body->GetMaterial(0) == nullptr)
	{
		return; // No material on slot 0 (unbuilt greybox state); tint later.
	}
	TintMID = Body->CreateAndSetMaterialInstanceDynamic(0);
	if (TintMID != nullptr)
	{
		// No-op when the material lacks this parameter (mannequin-safe).
		TintMID->SetVectorParameterValue(TintParameterName, CorpseTint);
	}
}

void ARCZombieCharacter::SetZombieMesh(USkeletalMesh* NewMesh)
{
	ZombieMesh = NewMesh;
	if (USkeletalMeshComponent* Body = GetMesh())
	{
		Body->SetSkeletalMesh(ZombieMesh);
	}
	ApplyTint();
}

void ARCZombieCharacter::PlayHitReact_Implementation(const FVector& HitDirection)
{
	// Intentionally empty: S5 implements the flinch on the anim blueprint.
	// (HitDirection is used by the override; silence unused warnings here.)
	(void)HitDirection;
}

void ARCZombieCharacter::RequestGroan()
{
	if (bDead)
	{
		return;
	}
	EmitZombieSound(EZombieSoundKind::Groan);
}

void ARCZombieCharacter::ScheduleNextGroan()
{
	if (!bAutoGroan || bDead)
	{
		return;
	}
	UWorld* World = GetWorld();
	if (World == nullptr)
	{
		return;
	}
	const float Delay = FMath::RandRange(
		FMath::Max(0.1f, GroanIntervalMin),
		FMath::Max(GroanIntervalMin, GroanIntervalMax));
	FTimerDelegate GroanDelegate;
	GroanDelegate.BindUObject(this, &ARCZombieCharacter::HandleGroanTimer);
	World->GetTimerManager().SetTimer(GroanHandle, GroanDelegate, Delay, false);
}

bool ARCZombieCharacter::IsWithinAmbientGroanRange() const
{
	// Ambient groans are flavour, not a threat cue: a zombie the player cannot
	// hear must not emit them at all (no delegate broadcast, no audio request).
	// Checked by the zombie itself so a whole map of idle zombies stays silent
	// instead of spending the shared growl slot and spamming requests.
	FVector Listener = FVector::ZeroVector;
	if (!URCGameAudio::GetListenerLocation(GetWorld(), Listener))
	{
		return true; // No listener yet (editor/preview): fail open.
	}
	return FVector::Dist(GetActorLocation(), Listener) <= URCGameAudio::GetZombieAudibleRangeCm();
}

void ARCZombieCharacter::HandleGroanTimer()
{
	GroanHandle.Invalidate();
	if (bDead)
	{
		return;
	}
	// Idle groaning is only audible up close; far zombies skip silently.
	if (IsWithinAmbientGroanRange())
	{
		EmitZombieSound(EZombieSoundKind::Groan);
	}
	ScheduleNextGroan(); // One-shot chain keeps intervals randomized.
}

void ARCZombieCharacter::EmitZombieSound(EZombieSoundKind SoundKind)
{
	// Delegate stays the public contract; the sample bank does the playback at
	// this zombie's location (positional, distance attenuated, globally capped).
	OnZombieSound.Broadcast(SoundKind);
	if (URCGameAudio* Audio = URCGameAudio::Get(GetWorld()))
	{
		Audio->PlayZombieVocal(SoundKind, GetActorLocation());
	}
}
