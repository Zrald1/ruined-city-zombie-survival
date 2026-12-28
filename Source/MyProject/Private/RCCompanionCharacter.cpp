// Ruined City -- companion character implementation (Stage 3, solo-authored).
#include "RCCompanionCharacter.h"

#include "URCBalanceData.h"
#include "RC.h"
#include "RCCompanionAIController.h"
#include "URCWeaponComponent.h"
#include "Animation/AnimationAsset.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

ARCCompanionCharacter::ARCCompanionCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// Body matches the player capsule (34 cm radius, 176 cm tall).
	GetCapsuleComponent()->InitCapsuleSize(34.0f, 88.0f);

	// AI-driven: face movement, no controller rotation.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.0f, 360.0f, 0.0f);
	Move->NavAgentProps.bCanCrouch = true;
	Move->SetCrouchedHalfHeight(60.0f);
	Move->MaxWalkSpeed = 420.0f; // Refreshed from balance in BeginPlay.
	Move->MaxWalkSpeedCrouched = 200.0f;

	GetMesh()->SetCollisionProfileName(FName(TEXT("CharacterMesh")));
	GetMesh()->SetRelativeLocationAndRotation(
		FVector(0.0f, 0.0f, -88.0f), FRotator(0.0f, -90.0f, 0.0f));

	// Greybox visual: in-project mannequin (same path the zombies use).
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> GreyboxMesh(
		TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	if (GreyboxMesh.Succeeded())
	{
		BodyMesh = GreyboxMesh.Object;
		GetMesh()->SetSkeletalMesh(BodyMesh);
	}
	else
	{
		UE_LOG(LogRC, Warning, TEXT("ARCCompanionCharacter: greybox mannequin mesh not found; set BodyMesh."));
	}

	AIControllerClass = ARCompanionAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::Spawned;
}

void ARCCompanionCharacter::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	ApplyLocomotionSpeeds();
	if (BodyMesh != nullptr)
	{
		GetMesh()->SetSkeletalMesh(BodyMesh);
	}
	ApplyJacketTint();
	AttachRifle();
	// Authored rifle-hold pose — the same clips the player's viewmodel uses,
	// so the companion carries the weapon two-handed like the player does.
	RifleIdleAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS")));
	RifleJogAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
		TEXT("/Game/Characters/Mannequins/Anims/Rifle/Jog/MF_Rifle_Jog_Fwd.MF_Rifle_Jog_Fwd")));
	if (RifleIdleAnim)
	{
		GetMesh()->PlayAnimation(RifleIdleAnim, true);
		CurrentRifleAnim = RifleIdleAnim;
	}
}

void ARCCompanionCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// Hold the authored rifle pose; swap to the jog clip while moving so the
	// companion reads as running-with-weapon instead of gliding.
	if (GetMesh() == nullptr || RifleIdleAnim == nullptr || bDead)
	{
		return;
	}
	const float Speed2D = GetVelocity().Size2D();
	UAnimationAsset* Want = (Speed2D > 20.0f && RifleJogAnim)
		? RifleJogAnim : RifleIdleAnim;
	if (Want != CurrentRifleAnim)
	{
		GetMesh()->PlayAnimation(Want, true);
		CurrentRifleAnim = Want;
	}
}

void ARCCompanionCharacter::AttachRifle()
{
	URCWeaponComponent::AttachRifleToBody(GetMesh(), this);
}

float ARCCompanionCharacter::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	if (bDead || DamageAmount <= 0.0f)
	{
		return 0.0f;
	}
	const float ActualDamage = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	Health = FMath::Max(0.0f, Health - ActualDamage);
	OnHealthChanged.Broadcast(this, Health, MaxHealth);
	if (Health <= 0.0f)
	{
		Die(EventInstigator, DamageCauser, DamageEvent);
	}
	return ActualDamage;
}

void ARCCompanionCharacter::HealToFull()
{
	if (bDead)
	{
		return;
	}
	Health = MaxHealth;
	OnHealthChanged.Broadcast(this, Health, MaxHealth);
}

void ARCCompanionCharacter::Heal(float Amount)
{
	if (bDead || Amount <= 0.0f || Health >= MaxHealth)
	{
		return;
	}
	Health = FMath::Clamp(Health + Amount, 0.0f, MaxHealth);
	OnHealthChanged.Broadcast(this, Health, MaxHealth);
}

void ARCCompanionCharacter::ApplyLocomotionSpeeds()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		return;
	}
	// Companions match the player so wedge follow never lags behind.
	float WalkMps = 4.2f, SprintMps = 5.8f, CrouchMps = 2.0f;
	if (URCBalanceData* B = URCBalanceData::Get(GetWorld()))
	{
		WalkMps = B->WalkSpeed;
		SprintMps = B->SprintSpeed;
		CrouchMps = B->CrouchSpeed;
	}
	Move->MaxWalkSpeed = FMath::Max(1.0f, SprintMps * 100.0f);
	Move->MaxWalkSpeedCrouched = FMath::Max(1.0f, CrouchMps * 100.0f);
	// Walk pace is the brain's default request; the value is unused here beyond
	// documenting the match (kept for the S5 stamina-parity pass).
	(void)WalkMps;
}

bool ARCCompanionCharacter::IsSyncCrouched() const
{
	return IsCrouched();
}

void ARCCompanionCharacter::ApplyJacketTint()
{
	USkeletalMeshComponent* Body = GetMesh();
	if (Body == nullptr || TintParameterName.IsNone())
	{
		return;
	}
	if (Body->GetMaterial(0) == nullptr)
	{
		return;
	}
	TintMID = Body->CreateAndSetMaterialInstanceDynamic(0);
	if (TintMID != nullptr)
	{
		TintMID->SetVectorParameterValue(TintParameterName, JacketColor);
	}
}

void ARCCompanionCharacter::Die(AController* Killer, AActor* DamageCauser, const FDamageEvent& DamageEvent)
{
	if (bDead)
	{
		return;
	}
	(void)Killer;
	bDead = true;

	DetachFromControllerPendingDestroy();
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->StopMovementImmediately();
		Move->DisableMovement();
	}

	// Casualty impulse (point-hit aware), then ragdoll. Corpses always persist:
	// hardcore weight demands the body stay where it fell.
	FVector Impulse = FVector::ZeroVector;
	FVector ImpulsePoint = GetActorLocation();
	bool bHasImpulse = false;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& PointEvent = static_cast<const FPointDamageEvent&>(DamageEvent);
		ImpulsePoint = PointEvent.HitInfo.ImpactPoint;
		if (!PointEvent.ShotDirection.IsNearlyZero())
		{
			Impulse = PointEvent.ShotDirection.GetSafeNormal() * 350.0f;
			bHasImpulse = true;
		}
	}
	else if (IsValid(DamageCauser))
	{
		const FVector Away = GetActorLocation() - DamageCauser->GetActorLocation();
		if (!Away.IsNearlyZero())
		{
			Impulse = Away.GetSafeNormal() * 250.0f;
			bHasImpulse = true;
		}
	}

	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	}
	if (USkeletalMeshComponent* Body = GetMesh())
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
	}

	OnCompanionDied.Broadcast(this, Callsign, GetActorLocation());
}
