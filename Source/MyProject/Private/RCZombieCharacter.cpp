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
#include "RCGrenadePickup.h"
#include "RCGrenadeProjectile.h"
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
	// Horde chase speeds are 1160 / 1740 cm/s: the stock 2048 cm/s^2
	// acceleration takes ~0.85 s to reach a wolf's top speed, so give the
	// horde a snappier ramp and keep RVO off (no group avoidance detours for
	// 150 bodies -- they must run straight at the player).
	Move->MaxAcceleration = 4096.0f;
	Move->bUseRVOAvoidance = false;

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
	// Corpse shove from an outer-band blast runs before the visual update so
	// the collapse pose is computed at the moved body location this frame.
	UpdateCorpseBlastShove(DeltaSeconds);
	UpdateImportedZombieVisual(DeltaSeconds);
	// Endless-horde invariant: once the horde is ALARMED every member chases at
	// its per-kind chase speed until death. Re-asserted every tick so a brain
	// state change, a gait switch or any stale ApplyLocomotionSpeed can never
	// leave a rushing zombie walking at 1.1 m/s. While the alarm is down the
	// zombie is in the STEALTH phase and keeps the normal FSM speeds, so this
	// block is skipped (a fail-open read of the alarm keeps the old behaviour
	// when there is no spawner, e.g. an isolated test map).
	if (bAlwaysChase && !bDead && IsHordeAlarmRaised())
	{
		if (CurrentGait != ERCZombieGait::Chase)
		{
			ApplyLocomotionSpeed(ERCZombieGait::Chase);
		}
		const float ChaseCm = FMath::Max(1.0f, GetChaseSpeedMps() * 100.0f);
		if (UCharacterMovementComponent* Move = GetCharacterMovement())
		{
			if (!FMath::IsNearlyEqual(Move->MaxWalkSpeed, ChaseCm, 1.0f))
			{
				Move->MaxWalkSpeed = ChaseCm;
			}
		}
	}
}

void ARCZombieCharacter::NotifyBlastIncoming(const FVector& BlastCentre, float BlastRadiusCm, bool bGibEligible)
{
	// Called by the grenade BEFORE its ApplyDamage lands, so Die() (which runs
	// inside that call) can flavour the death as a blast death.
	bBlastPending = true;
	bBlastGibEligible = bGibEligible;
	PendingBlastCentre = BlastCentre;
	const float Radius = FMath::Max(1.0f, BlastRadiusCm);
	const float Dist = FVector::Dist(GetActorLocation(), BlastCentre);
	PendingBlastStrength = FMath::Clamp(1.0f - Dist / Radius, 0.0f, 1.0f);
}

void ARCZombieCharacter::ClearBlastIncoming()
{
	// Survivors (and any non-lethal frame) drop the context so a later,
	// unrelated death is never mistaken for a blast death.
	bBlastPending = false;
	bBlastGibEligible = false;
	PendingBlastStrength = 0.0f;
}

void ARCZombieCharacter::UpdateCorpseBlastShove(float DeltaSeconds)
{
	if (BlastShoveLeft <= 0.0f)
	{
		return;
	}
	BlastShoveLeft = FMath::Max(0.0f, BlastShoveLeft - DeltaSeconds);
	// Decaying slide: full speed on the first frame, easing to a stop. The
	// corpse's capsule collision is already off at this point, so SetActorLocation
	// could not sweep -- a manual trace against world geometry is what stops the
	// body at a wall instead of sliding it through.
	const float Alpha = FMath::Clamp(BlastShoveLeft / FMath::Max(0.01f, BlastCorpseShoveSeconds), 0.0f, 1.0f);
	const FVector Step = BlastShoveDir * BlastCorpseShoveCmS * Alpha * DeltaSeconds;
	if (!Step.IsNearlyZero())
	{
		const FVector From = GetActorLocation() + FVector(0.0f, 0.0f, 40.0f);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RCZombieCorpseShove), false, this);
		FHitResult Hit;
		FVector Target = From + Step;
		if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Hit, From, Target,
			ECC_WorldStatic, Params))
		{
			// Stop just short of the obstruction.
			Target = Hit.ImpactPoint - Step.GetSafeNormal() * 40.0f;
			BlastShoveLeft = 0.0f;
		}
		AddActorWorldOffset(FVector(Target.X - From.X, Target.Y - From.Y, 0.0f));
	}
	if (BlastShoveLeft <= 0.0f)
	{
		BlastShoveDir = FVector::ZeroVector;
	}
}

void ARCZombieCharacter::HideBodyForGib()
{
	// The blast consumed the body: no intact corpse may be left behind. Every
	// visual layer (mannequin fallback, poseable layers, skeletal attack/wolf
	// meshes) goes dark, and the actor stops costing tick + collision.
	if (USkeletalMeshComponent* Body = GetMesh())
	{
		Body->SetVisibility(false);
		Body->SetHiddenInGame(true);
		Body->SetComponentTickEnabled(false);
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	for (UPoseableMeshComponent* Visual : ImportedVisualMeshes)
	{
		if (IsValid(Visual))
		{
			Visual->SetVisibility(false);
			Visual->SetHiddenInGame(true);
			Visual->SetComponentTickEnabled(false);
		}
	}
	for (USkeletalMeshComponent* AttackVisual : ImportedAttackMeshes)
	{
		if (IsValid(AttackVisual))
		{
			AttackVisual->SetVisibility(false);
			AttackVisual->SetHiddenInGame(true);
			AttackVisual->SetComponentTickEnabled(false);
			AttackVisual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	if (HeadBlocker)
	{
		HeadBlocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	// Corpse is a husk from here on: freeze it, but let the actor live a beat so
	// the pickup drop, kill credit and spawner counts finish settling.
	bCorpseSettled = true;
	SetActorEnableCollision(false);
	SetActorTickEnabled(false);
}

void ARCZombieCharacter::SpawnGibChunks(const FVector& BlastCentre, float BlastStrength)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const int32 Count = FMath::RandRange(
		FMath::Max(1, FMath::Min(GibChunkCountMin, GibChunkCountMax)),
		FMath::Max(GibChunkCountMin, GibChunkCountMax));
	// Wolf bodies are lower and smaller: scale chunk size and launch height so
	// the burst matches the silhouette it came from.
	const bool bWolf = (ZombieKind == EZombieKind::Wolf);
	const float BodyScale = bWolf ? 0.72f : 1.0f;
	// Torso band: the capsule centre sits at the body's middle (humanoid half
	// height 88, wolf 55), so chunks come from around there, not the feet.
	const float TorsoLiftCm = bWolf ? 12.0f : 22.0f;
	const FVector Origin = GetActorLocation() + FVector(0.0f, 0.0f, TorsoLiftCm);
	const float Strength = FMath::Clamp(BlastStrength, 0.0f, 1.0f);

	const float Speed = FMath::Lerp(GibSpeedMinCmS, GibSpeedMaxCmS, Strength);
	const float UpKick = FMath::Lerp(GibUpKickMinCmS, GibUpKickMaxCmS, Strength);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.Owner = nullptr;

	int32 Spawned = 0;
	for (int32 i = 0; i < Count; ++i)
	{
		// ---- Spawn point: random point in a small sphere around the torso ----
		const FVector Offset = FMath::VRand() * FMath::FRandRange(0.0f, FMath::Max(0.0f, GibScatterRadiusCm));
		const FVector Loc = Origin + Offset;

		// ---- Irregular chunk scale (never a clean cube) ----
		const float BaseCm = FMath::FRandRange(6.0f, 15.0f) * BodyScale;
		FVector Scale(
			BaseCm * FMath::FRandRange(0.7f, 1.9f),
			BaseCm * FMath::FRandRange(0.5f, 1.1f),
			BaseCm * FMath::FRandRange(0.35f, 0.8f));
		// Engine primitives are 100 cm at scale 1.
		Scale /= 100.0f;

		// ---- Outward velocity: away from the blast, plus the upward kick ----
		FVector Outward = (Loc - BlastCentre).GetSafeNormal();
		if (Outward.IsNearlyZero())
		{
			Outward = FMath::VRand();
		}
		const FVector Velocity =
			Outward * Speed * FMath::FRandRange(0.65f, 1.15f)
			+ FVector::UpVector * UpKick * FMath::FRandRange(0.6f, 1.25f)
			+ FMath::VRand() * 110.0f;

		const FVector Spin(
			FMath::FRandRange(-520.0f, 520.0f),
			FMath::FRandRange(-520.0f, 520.0f),
			FMath::FRandRange(-520.0f, 520.0f));

		const bool bBone = FMath::FRand() < FMath::Clamp(GibBoneChunkFraction, 0.0f, 1.0f);

		if (ARCGibChunk* Chunk = World->SpawnActor<ARCGibChunk>(
			ARCGibChunk::StaticClass(), Loc, FMath::VRand().Rotation(), SpawnParams))
		{
			Chunk->SetActorScale3D(Scale);
			Chunk->InitChunk(Velocity, Spin, GibDespawnSeconds, GibSinkSeconds,
				GibRestitution, GibMaxBounces, bBone);
			++Spawned;
		}
	}

	UE_LOG(LogRC, Display,
		TEXT("Gib: %s blown apart - %d chunk(s), strength=%.2f, kind=%d, blastDist=%.0fcm"),
		*GetName(), Spawned, Strength, (int32)ZombieKind,
		FVector::Dist(GetActorLocation(), BlastCentre));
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
	EZombieKind Kind, FVector& OutValidatedLocation, const FString& LogKey,
	ERCSpawnReject* OutReject)
{
	// Shared by every zombie spawn path (URCZombieSpawner scatter/home spawns,
	// horde waves and ARCSpawnDirector defense waves). Two required gates:
	//   1. GROUND: a downward line trace must find a walkable floor directly
	//      under the candidate (a pure wall face hit is rejected -- a wall is
	//      vertical, so the capsule would be shoved into it by the sweep and
	//      the point is not standable), with a small clearance lift, and the
	//      candidate must not sit on a roof far above the caller's point.
	//   2. OVERLAP: a capsule sweep/overlap against blocking WorldStatic
	//      geometry using the kind's own capsule, lifted so the capsule BOTTOM
	//      rests GroundZ + clearance. The floor plane itself is below the
	//      capsule, so it never trips the overlap (the old bug: the capsule
	//      centre was fed in without a floor-relative lift, so the half-height
	//      overlapped the ground slab and every candidate failed).
	// Navmesh projection is PREFERRED but NOT REQUIRED: the AI brain already
	// falls back to direct AddMovementInput steering (swept by
	// CharacterMovement), so a missing/unbuilt runtime navmesh must not stop
	// zombies spawning. When a navmesh exists and projects inside the sane
	// delta, the projection snaps XY onto the walkable surface; Z always comes
	// from the ground trace.
	// Nearby candidates are tried in a small ring before giving up.
	float RadiusCm = 34.0f;
	float HalfHeightCm = 88.0f;
	GetKindCapsuleSize(Kind, RadiusCm, HalfHeightCm);
	// Clearance above the traced floor, and the capsule radius probe height
	// (the capsule's spherical bottom cap is widest at its centre).
	const float GroundClearanceCm = 4.0f;
	const float ProbeUpCm = HalfHeightCm + GroundClearanceCm;
	const float ProbeDownCm = FMath::Max(HalfHeightCm * 2.0f, 400.0f);
	// A wall/half-space hit is not a floor: the face normal must point UP.
	const float MinFloorNormalZ = 0.5f;

	if (!World)
	{
		OutValidatedLocation = CandidateUE;
		if (OutReject)
		{
			*OutReject = ERCSpawnReject::Ground;
		}
		return false;
	}

	UNavigationSystemV1* NavSys = UNavigationSystemV1::GetCurrent(World);
	const FVector Extent(300.0f, 300.0f, 300.0f);
	// A projection that moves the point farther than this means the raw input
	// was off-navmesh (inside/behind geometry) -> use the raw point instead.
	const float MaxNavDeltaCm = 150.0f;
	// Ring of nearby fallbacks, in cm.
	static const float RingOffsetsCm[] = { 0.0f, 60.0f, 120.0f, 200.0f, 320.0f };
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(RadiusCm, HalfHeightCm);
	// First pass keeps the caller's Z band (never spawn on a roof/other
	// storey); the second pass widens it only as a last resort.
	bool bSawGroundReject = false;
	bool bSawOverlapReject = false;

	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const float MinFloorZ = CandidateUE.Z - (Pass == 0 ? 250.0f : 900.0f);
		const float MaxFloorZ = CandidateUE.Z + 250.0f;
		for (const float RingCm : RingOffsetsCm)
		{
			// Deterministic 8-direction ring so a rejected spot is nudged, not rerolled.
			const int32 Directions = (RingCm <= 0.0f) ? 1 : 8;
			for (int32 Dir = 0; Dir < Directions; ++Dir)
			{
				const float Angle = (2.0f * PI * (float)Dir) / (float)Directions;
				const FVector Offset(FMath::Cos(Angle) * RingCm, FMath::Sin(Angle) * RingCm, 0.0f);
				FVector Probe = CandidateUE + Offset;

				// ---- Optional: snap XY onto the navmesh when one exists ----
				// Preferred, never required: no navmesh (or a projection that
				// jumps far / comes from another storey) simply keeps the raw XY.
				if (NavSys)
				{
					FNavLocation Projected;
					if (NavSys->ProjectPointToNavigation(Probe + FVector(0.0f, 0.0f, 50.0f), Projected, Extent))
					{
						if (FVector::Dist2D(Projected.Location, Probe) <= MaxNavDeltaCm
							&& FMath::Abs(Projected.Location.Z - Probe.Z) <= 200.0f)
						{
							// XY only: Z always comes from the ground trace below.
							Probe = FVector(Projected.Location.X, Projected.Location.Y, Probe.Z);
						}
					}
				}

				// ---- Gate 1: ground line trace -> stand the capsule on the floor ----
				// Trace starts a touch above the capsule-bottom band so a floor
				// at (or very slightly above) the candidate is still found.
				const FVector TraceStart = Probe + FVector(0.0f, 0.0f, ProbeUpCm + 50.0f);
				const FVector TraceEnd = Probe - FVector(0.0f, 0.0f, ProbeDownCm);
				FCollisionQueryParams TraceParams(FName(TEXT("RCZombieSpawnGround")), false);
				FHitResult Floor;
				const bool bHit = World->LineTraceSingleByChannel(Floor, TraceStart, TraceEnd,
					ECC_WorldStatic, TraceParams);
				if (!bHit || Floor.ImpactNormal.Z < MinFloorNormalZ)
				{
					bSawGroundReject = true;
					continue; // No floor (or a wall face): not a standable point.
				}
				if (Floor.ImpactPoint.Z < MinFloorZ || Floor.ImpactPoint.Z > MaxFloorZ)
				{
					bSawGroundReject = true;
					continue; // Roof / other storey / pit: reject.
				}
				// Capsule centre: bottom rests GroundZ + clearance. The capsule
				// bottom cap is a sphere of RadiusCm centred at
				// (GroundZ + clearance + RadiusCm); the floor plane is below it,
				// so the overlap below can never be tripped by the ground.
				const float GroundZ = Floor.ImpactPoint.Z;
				const FVector Candidate(Probe.X, Probe.Y, GroundZ + GroundClearanceCm + HalfHeightCm);

				// ---- Gate 2: capsule overlap against blocking world-static ----
				// The capsule is lifted onto the floor first, so only real
				// geometry (walls, rocks, props, building interiors) blocks here.
				FCollisionQueryParams OverlapParams(FName(TEXT("RCZombieSpawnCheck")), false);
				if (Floor.GetActor())
				{
					OverlapParams.AddIgnoredActor(Floor.GetActor());
				}
				if (World->OverlapBlockingTestByChannel(Candidate, FQuat::Identity,
					ECC_WorldStatic, Shape, OverlapParams))
				{
					bSawOverlapReject = true;
					continue; // Inside a wall/rock: try the next candidate.
				}
				OutValidatedLocation = Candidate;
				if (OutReject)
				{
					*OutReject = ERCSpawnReject::None;
				}
				return true;
			}
		}
	}

	if (OutReject)
	{
		// Report the dominant gate: an overlap reject means a floor existed
		// but the body could not fit (wall/building); pure ground rejects mean
		// there was nothing standable under the point.
		*OutReject = (bSawOverlapReject && !bSawGroundReject) ? ERCSpawnReject::Overlap
			: (bSawGroundReject ? ERCSpawnReject::Ground : ERCSpawnReject::Overlap);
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

bool ARCZombieCharacter::IsHordeAlarmRaised() const
{
	// Fail open: no spawner (editor preview / isolated test map) or no alarm
	// flag available -> treat the horde as already rushing, preserving the
	// pre-stealth always-chase behaviour.
	const UWorld* World = GetWorld();
	if (!World)
	{
		return true;
	}
	const URCZombieSpawner* Spawner = URCZombieSpawner::Get(World);
	if (!Spawner)
	{
		return true;
	}
	return Spawner->IsHordeAlarmed();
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
	// Per-kind horde chase speed = player SprintSpeed x kind multiplier
	// (Walker 1.25, Runner 1.5, Brute 1.75, Wolf 2.25) and it is a hard floor:
	// the balance value may raise a kind's speed but never undercut it, so no
	// CSV or data asset can slow the horde below its contract.
	float Sprint = 5.8f;
	float Chase = ZombieKind == EZombieKind::Wolf ? 13.05f : 7.25f;
	float Mult = ZombieKind == EZombieKind::Wolf ? 2.25f : 1.25f;
	if (const URCBalanceData* B = GetBalance())
	{
		Sprint = FMath::Max(0.1f, B->SprintSpeed);
		switch (ZombieKind)
		{
		case EZombieKind::Runner:
			Chase = B->ZombieChaseSpeedRunner;
			Mult = B->HordeChaseMultRunner;
			break;
		case EZombieKind::Brute:
			Chase = B->ZombieChaseSpeedBrute;
			Mult = B->HordeChaseMultBrute;
			break;
		case EZombieKind::Wolf:
			Chase = B->WolfChaseSpeed;
			Mult = B->HordeChaseMultWolf;
			break;
		case EZombieKind::Walker:
		default:
			Chase = B->ZombieChaseSpeed;
			Mult = B->HordeChaseMultWalker;
			break;
		}
	}
	return FMath::Max(Chase, FMath::Max(0.25f, Mult) * Sprint);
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
	// A pending blast (set by ARCGrenadeProjectile::Explode just before its
	// ApplyDamage) overrides the hit-derived impulse: the explosion IS the blow.
	FVector Impulse = FVector::ZeroVector;
	FVector ImpulsePoint = GetActorLocation();
	bool bHasImpulse = false;
	const bool bBlastKill = bBlastPending;
	const bool bGibThisDeath = bBlastPending && bBlastGibEligible;
	const FVector BlastCentre = PendingBlastCentre;
	const float BlastStrength = PendingBlastStrength;
	if (bBlastKill)
	{
		const FVector Away = (GetActorLocation() - BlastCentre).GetSafeNormal();
		if (!Away.IsNearlyZero())
		{
			Impulse = Away * 350.0f * DeathImpulseScale;
			bHasImpulse = true;
		}
	}
	else if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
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
	FVector BlastAway = FVector::ZeroVector;
	if (bBlastKill)
	{
		// Outer-band blast kill: the body must fall AWAY from the explosion,
		// not "backward" relative to its own facing. Turn the corpse so its
		// forward axis points down-range from the blast, then use the normal
		// face-down collapse, and slide it out along that direction.
		BlastAway = GetActorLocation() - BlastCentre;
		BlastAway.Z = 0.0f;
		if (!BlastAway.Normalize())
		{
			BlastAway = FMath::VRand();
			BlastAway.Z = 0.0f;
			BlastAway = BlastAway.GetSafeNormal();
		}
		SetActorRotation(BlastAway.Rotation());
		bCorpseFallsForward = true;
		CorpseFallSide = FMath::RandBool() ? 1.0f : -1.0f;
	}
	else if (bHasImpulse)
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
	if (bGibThisDeath)
	{
		// ---- Inner-band blast: blow the body apart ----
		// Poseable meshes cannot ragdoll or be truly dismembered, so the body is
		// CONSUMED (all visuals hidden, no collapse) and the blast's force is
		// sold by a burst of physical chunks (ARCZombieCharacter::SpawnGibChunks).
		bGibbed = true;
		SpawnGibChunks(BlastCentre, BlastStrength);
		HideBodyForGib();
	}
	else if (bImportedVisualsReady)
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

	// Outer-band blast kill: start the slide away from the explosion (driven in
	// Tick until it decays to a stop, swept so it halts at walls).
	if (bBlastKill && !bGibbed && !BlastAway.IsNearlyZero() && BlastCorpseShoveSeconds > 0.0f)
	{
		BlastShoveDir = BlastAway;
		BlastShoveLeft = BlastCorpseShoveSeconds;
	}

	// Corpse policy: persist, or clean up after CorpseLifeSpan. A gibbed body is
	// already consumed and only needs a beat for the drop/credit to settle.
	if (bGibbed)
	{
		SetLifeSpan(0.15f);
	}
	else if (!bPersistCorpse)
	{
		SetLifeSpan(FMath::Max(1.0f, CorpseLifeSpan));
	}

	// The blast context belongs to this death only.
	ClearBlastIncoming();

	OnZombieDied.Broadcast(this, Killer, DamageCauser);
	EmitZombieSound(EZombieSoundKind::Death);

	// Death drop: always one glowing orb at the corpse; one roll per kill picks
	// WHICH pickup (90% magazine / 10% grenade at GrenadeDropChance = 0.1).
	// Player overlap grants the reward (see ARCAmmoPickup / ARCGrenadePickup).
	if (UWorld* World = GetWorld())
	{
		const FVector DropLoc = GetActorLocation() + FVector(0.0f, 0.0f, 30.0f);
		const bool bGrenadeDrop = FMath::FRand() < FMath::Clamp(GrenadeDropChance, 0.0f, 1.0f);
		const TCHAR* DropType = bGrenadeDrop ? TEXT("Grenade") : TEXT("Magazine");
		AActor* Spawned = bGrenadeDrop
			? static_cast<AActor*>(World->SpawnActor<ARCGrenadePickup>(DropLoc, FRotator::ZeroRotator))
			: static_cast<AActor*>(World->SpawnActor<ARCAmmoPickup>(DropLoc, FRotator::ZeroRotator));
		UE_LOG(LogRC, Display,
			TEXT("ZombieDrop: %s spawned (%s, grenadeChance=%.2f) at %s"),
			DropType, Spawned ? TEXT("ok") : TEXT("FAILED"), GrenadeDropChance,
			*DropLoc.ToCompactString());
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
