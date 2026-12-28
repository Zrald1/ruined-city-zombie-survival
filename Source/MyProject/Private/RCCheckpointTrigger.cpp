// Ruined City -- checkpoint trigger implementation (Stage 3, solo-authored).
#include "RCCheckpointTrigger.h"

#include "RC.h"
#include "RCCompanionCharacter.h"
#include "RCSaveSubsystem.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

ARCCheckpointTrigger::ARCCheckpointTrigger()
{
	PrimaryActorTick.bCanEverTick = false;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	SetRootComponent(TriggerBox);
	TriggerBox->SetBoxExtent(FVector(300.0f, 300.0f, 200.0f));
	TriggerBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerBox->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

void ARCCheckpointTrigger::BeginPlay()
{
	Super::BeginPlay();
	TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ARCCheckpointTrigger::HandleOverlap);
}

void ARCCheckpointTrigger::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
	const FHitResult& SweepResult)
{
	(void)OverlappedComponent;
	(void)OtherComp;
	(void)OtherBodyIndex;
	(void)bFromSweep;
	(void)SweepResult;
	if (CheckpointName.IsNone() || !IsValid(OtherActor) || !OtherActor->IsA(APawn::StaticClass()))
	{
		return;
	}
	// Player pawn only (index 0); companions/zombies must not trip checkpoints.
	if (OtherActor != UGameplayStatics::GetPlayerPawn(this, 0))
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastSaveTime < DebounceS)
	{
		return;
	}
	LastSaveTime = Now;

	if (URCSaveSubsystem* Saves = GetWorld()->GetSubsystem<URCSaveSubsystem>())
	{
		Saves->SaveCheckpoint(CheckpointName, GetActorLocation(), GetActorRotation());
	}
	if (bHealSquad)
	{
		TArray<AActor*> Squad;
		UGameplayStatics::GetAllActorsOfClass(this, ARCCompanionCharacter::StaticClass(), Squad);
		for (AActor* A : Squad)
		{
			if (ARCCompanionCharacter* C = Cast<ARCCompanionCharacter>(A))
			{
				C->HealToFull();
			}
		}
		UE_LOG(LogRC, Log, TEXT("Checkpoint %s: squad healed."), *CheckpointName.ToString());
	}
}
