// Ruined City -- stair-walk verification probe (spawned by `rc.stairprobe`).
// Teleports the player pawn to the corner-market stair base, injects forward
// movement input along the stair's climb direction and logs the z progression.
// PASS when the pawn z gets within 40 cm of the slab-top world z inside 8 s.
#include "RCStairProbeRunner.h"

#include "RC.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	/** Mesh-local corner-market stair constants, in mesh units -> cm (x100). */
	const FVector StairBaseLocalCm(22.0f, -1.0f, 6.0f);  // UE mesh Y is mirrored vs Blender (proven by the StairScan heightmap)
	const FVector StairClimbAxisLocal(0.0f, -1.0f, 0.0f);  // climb toward -Y in UE mesh space
	const float StairSlabTopLocalZ = 35.2f;
	const float StairBackOffCm = 60.0f;
	const float StairTeleportLiftCm = 20.0f;
	const float StairProbeDurationS = 8.0f;
	const float StairProbeLogIntervalS = 0.25f;
	const float StairPassZToleranceCm = 40.0f;
}

ARCStairProbeRunner::ARCStairProbeRunner()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ARCStairProbeRunner::Finish(bool bPass, const FVector& PawnLoc, float SoleZ, float TimeSeconds)
{
	if (bDone)
	{
		return;
	}
	bDone = true;
	if (bPass)
	{
		UE_LOG(LogRC, Log, TEXT("StairProbe: PASS reached_slab z=%.1f t=%.2f"), SoleZ, TimeSeconds);
	}
	else
	{
		UE_LOG(LogRC, Log, TEXT("StairProbe: FAIL maxz=%.1f endpos=(%.1f,%.1f,%.1f)"),
			MaxZ, PawnLoc.X, PawnLoc.Y, SoleZ);
	}
	Destroy();
}

void ARCStairProbeRunner::ScanInterior(AStaticMeshActor* Market)
{
	// Heightmap scan of the market collision in MESH-LOCAL coordinates: for a
	// grid over the footprint, trace straight down in world space and convert
	// the hit back to local. The stair appears as a band of steadily rising z
	// steps (~1.4 local cm per tread) - this reveals where the stair REALLY is
	// in UE mesh space regardless of any Blender<->UE axis conversion theory.
	const FTransform ToWorld = Market->GetActorTransform();
	const FTransform ToLocal = ToWorld.Inverse();
	FCollisionQueryParams Params;
	Params.bTraceComplex = true;
	Params.bReturnPhysicalMaterial = false;

	for (int32 Gy = -48; Gy <= 48; Gy += 4)
	{
		FString Row;
		Row.Reserve(200);
		for (int32 Gx = -48; Gx <= 48; Gx += 4)
		{
			const FVector LocalTop(Gx, Gy, 75.0f);
			const FVector LocalBottom(Gx, Gy, -5.0f);
			const FVector WorldTop = ToWorld.TransformPosition(LocalTop);
			const FVector WorldBottom = ToWorld.TransformPosition(LocalBottom);
			FHitResult Hit;
			const bool bHit = GetWorld()->LineTraceSingleByChannel(
				Hit, WorldTop, WorldBottom, ECC_WorldStatic, Params);
			if (bHit && Hit.GetActor() == Market)
			{
				const FVector LocalHit = ToLocal.TransformPosition(Hit.ImpactPoint);
				Row += FString::Printf(TEXT("%d,"), FMath::RoundToInt32(LocalHit.Z));
			}
			else
			{
				Row += TEXT(".," );
			}
		}
		UE_LOG(LogRC, Log, TEXT("StairScan: y=%d z=%s"), Gy, *Row);
	}
	UE_LOG(LogRC, Log, TEXT("StairScan: done (grid x/y -48..48 step 4 local cm, z values local cm, .=no hit)"));
}

void ARCStairProbeRunner::Arm()
{
	// Locate the single corner-market actor by its static mesh asset name.
	AStaticMeshActor* Market = nullptr;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		AStaticMeshActor* Actor = *It;
		const UStaticMeshComponent* MeshComp = Actor ? Actor->GetStaticMeshComponent() : nullptr;
		const UStaticMesh* Mesh = MeshComp ? MeshComp->GetStaticMesh() : nullptr;
		if (Mesh != nullptr && Mesh->GetName() == TEXT("SM_CornerMarket"))
		{
			Market = Actor;
			break;
		}
	}
	if (Market == nullptr)
	{
		bDone = true;
		UE_LOG(LogRC, Log, TEXT("StairProbe: FAIL no-market"));
		Destroy();
		return;
	}
	ScanInterior(Market);

	// Mesh-local -> world through the actor transform. Local units are metres in
	// the source art; x100 converts to cm before the transform (the actor scale
	// then applies, as the measured facts describe).
	const FTransform MarketToWorld = Market->GetActorTransform();
	BasePoint = MarketToWorld.TransformPosition(StairBaseLocalCm);
	SlabTopZ = MarketToWorld.TransformPosition(FVector(StairBaseLocalCm.X, StairBaseLocalCm.Y, StairSlabTopLocalZ)).Z;
	ClimbDir = MarketToWorld.GetRotation().RotateVector(StairClimbAxisLocal);
	ClimbDir = FVector(ClimbDir.X, ClimbDir.Y, 0.0f).GetSafeNormal();
	if (ClimbDir.IsNearlyZero())
	{
		ClimbDir = FVector::ForwardVector;
	}

	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	if (Pawn == nullptr || PC == nullptr)
	{
		bDone = true;
		UE_LOG(LogRC, Log, TEXT("StairProbe: FAIL no-player"));
		Destroy();
		return;
	}

	// Stand just behind the stair base, lifted clear of interpenetration. The
	// base point is the standing SURFACE, while a pawn's actor location is its
	// capsule centre, so the capsule half height is added to the 20 cm clearance.
	CapsuleHalfHeightCm = 88.0f;
	if (const ACharacter* PawnChar = Cast<ACharacter>(Pawn))
	{
		if (const UCapsuleComponent* Capsule = PawnChar->GetCapsuleComponent())
		{
			CapsuleHalfHeightCm = Capsule->GetScaledCapsuleHalfHeight();
		}
	}
	const FVector TeleportLoc = BasePoint - ClimbDir * StairBackOffCm
		+ FVector(0.0f, 0.0f, CapsuleHalfHeightCm + StairTeleportLiftCm);
	const float ClimbYaw = ClimbDir.Rotation().Yaw;
	PC->SetControlRotation(FRotator(0.0f, ClimbYaw, 0.0f));
	Pawn->SetActorRotation(FRotator(0.0f, ClimbYaw, 0.0f));
	Pawn->SetActorLocation(TeleportLoc, false, nullptr, ETeleportType::TeleportPhysics);
	if (ACharacter* PawnAsChar = Cast<ACharacter>(Pawn))
	{
		if (UCharacterMovementComponent* Move = PawnAsChar->GetCharacterMovement())
		{
			Move->StopMovementImmediately();
		}
	}
	Pawn->ConsumeMovementInputVector(); // clear any pending input from before the teleport.

	MaxZ = Pawn->GetActorLocation().Z - CapsuleHalfHeightCm;
	bArmed = true;
	NextLogTime = StairProbeLogIntervalS;
	// NOTE: every z below is the pawn's SOLE z (actor z - capsule half height) so
	// it is directly comparable to the slab-top surface z printed here.
	UE_LOG(LogRC, Log, TEXT("StairProbe: armed market=%s base=(%.1f,%.1f,%.1f) climb=(%.3f,%.3f,%.3f) slabtopz=%.1f halfheight=%.1f"),
		*Market->GetName(), BasePoint.X, BasePoint.Y, BasePoint.Z,
		ClimbDir.X, ClimbDir.Y, ClimbDir.Z, SlabTopZ, CapsuleHalfHeightCm);
}

void ARCStairProbeRunner::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bDone)
	{
		return;
	}
	++Frames;
	if (!bArmed)
	{
		// Give the world a few frames to finish its own startup (pawn possessed).
		if (Frames < 30)
		{
			return;
		}
		Arm();
		return;
	}

	APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Pawn == nullptr)
	{
		Finish(false, FVector::ZeroVector, 0.0f, ElapsedSeconds);
		return;
	}

	ElapsedSeconds += DeltaTime;

	// Forward input along the climb direction, same direct AddMovementInput path
	// the zombie brain uses (consumed by the character movement component).
	Pawn->AddMovementInput(ClimbDir, 1.0f);

	const FVector PawnLoc = Pawn->GetActorLocation();
	// Sole z: the feet height, directly comparable to the slab-top surface z.
	const float SoleZ = PawnLoc.Z - CapsuleHalfHeightCm;
	MaxZ = FMath::Max(MaxZ, SoleZ);

	if (ElapsedSeconds >= NextLogTime)
	{
		NextLogTime += StairProbeLogIntervalS;
		UE_LOG(LogRC, Log, TEXT("StairProbe: t=%.2f x=%.1f y=%.1f z=%.1f speed=%.1f"),
			ElapsedSeconds, PawnLoc.X, PawnLoc.Y, SoleZ, Pawn->GetVelocity().Size2D());
	}

	if (SoleZ >= SlabTopZ - StairPassZToleranceCm)
	{
		Finish(true, PawnLoc, SoleZ, ElapsedSeconds);
		return;
	}
	if (ElapsedSeconds >= StairProbeDurationS)
	{
		Finish(false, PawnLoc, SoleZ, ElapsedSeconds);
	}
}
