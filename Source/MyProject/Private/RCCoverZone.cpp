// Ruined City -- cover volume implementation.
#include "RCCoverZone.h"

#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"

namespace
{
	const FName CrouchTag(TEXT("Crouched"));
}

ARCCoverZone::ARCCoverZone()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = false;

	CoverVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("CoverVolume"));
	SetRootComponent(CoverVolume);
	CoverVolume->InitBoxExtent(FVector(300.0f, 300.0f, 200.0f)); // generator resizes per row
	CoverVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CoverVolume->SetCollisionObjectType(ECC_WorldDynamic);
	CoverVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	CoverVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	CoverVolume->SetGenerateOverlapEvents(true);
}

void ARCCoverZone::BeginPlay()
{
	Super::BeginPlay();
	if (CoverVolume)
	{
		CoverVolume->OnComponentBeginOverlap.AddDynamic(this, &ARCCoverZone::HandleOverlapBegin);
		CoverVolume->OnComponentEndOverlap.AddDynamic(this, &ARCCoverZone::HandleOverlapEnd);
	}
}

void ARCCoverZone::EndPlay(EEndPlayReason::Type EndPlayReason)
{
	if (CoverVolume)
	{
		CoverVolume->OnComponentBeginOverlap.RemoveDynamic(this, &ARCCoverZone::HandleOverlapBegin);
		CoverVolume->OnComponentEndOverlap.RemoveDynamic(this, &ARCCoverZone::HandleOverlapEnd);
	}
	OverlappingActors.Empty();
	Super::EndPlay(EndPlayReason);
}

bool ARCCoverZone::IsHiddenFor(AActor* Other) const
{
	if (!Other || !CoverVolume)
	{
		return false;
	}
	// Cached overlap state (AActor::IsOverlappingActor) + crouch gate.
	if (!IsOverlappingActor(Other) && !OverlappingActors.Contains(Other))
	{
		return false;
	}
	return IsCrouchedActor(Other);
}

float ARCCoverZone::GetSightRangeCmFor(AActor* Target) const
{
	return IsHiddenFor(Target) ? SightCoveredCm : SightOpenCm;
}

bool ARCCoverZone::IsActorHiddenInAnyCover(UWorld* World, AActor* Actor)
{
	if (!World || !Actor)
	{
		return false;
	}
	for (TActorIterator<ARCCoverZone> It(World); It; ++It)
	{
		if (IsValid(*It) && (*It)->IsHiddenFor(Actor))
		{
			return true;
		}
	}
	return false;
}

float ARCCoverZone::GetSightRangeCm(UWorld* World, AActor* Actor, float OpenCm, float CoveredCm)
{
	return IsActorHiddenInAnyCover(World, Actor) ? CoveredCm : OpenCm;
}

void ARCCoverZone::HandleOverlapBegin(UPrimitiveComponent* /*OverlappedComp*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/, bool /*bFromSweep*/, const FHitResult& /*SweepResult*/)
{
	if (!OtherActor || OtherActor == this || !OtherActor->IsA(APawn::StaticClass()))
	{
		return;
	}
	OverlappingActors.Add(OtherActor);
	OnActorEnterCover.Broadcast(this, OtherActor);
}

void ARCCoverZone::HandleOverlapEnd(UPrimitiveComponent* /*OverlappedComp*/, AActor* OtherActor,
	UPrimitiveComponent* /*OtherComp*/, int32 /*OtherBodyIndex*/)
{
	if (!OtherActor || OtherActor == this)
	{
		return;
	}
	OverlappingActors.Remove(OtherActor);
	if (OtherActor->IsA(APawn::StaticClass()))
	{
		OnActorExitCover.Broadcast(this, OtherActor);
	}
}

bool ARCCoverZone::IsCrouchedActor(const AActor* Other)
{
	if (const ACharacter* Char = Cast<ACharacter>(Other))
	{
		return Char->IsCrouched(); // replicated bIsCrouched; player sets NavAgentProps.bCanCrouch
	}
	return Other->ActorHasTag(CrouchTag);
}
