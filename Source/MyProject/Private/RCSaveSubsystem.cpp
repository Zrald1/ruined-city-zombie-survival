// Ruined City -- save subsystem implementation (Stage 3, solo-authored).
#include "RCSaveSubsystem.h"

#include "RC.h"
#include "RCCheckpointSave.h"
#include "RCCompanionAIController.h"
#include "RCProceduralAudio.h"
#include "RCCompanionCharacter.h"
#include "RCObjectiveManager.h"
#include "RCPlayerCharacter.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

void URCSaveSubsystem::SaveCheckpoint(FName CheckpointName, FVector PlayerLocation, FRotator PlayerRotation)
{
	UCCheckpointSave* Save = Cast<UCCheckpointSave>(
		UGameplayStatics::CreateSaveGameObject(UCCheckpointSave::StaticClass()));
	if (Save == nullptr)
	{
		return;
	}
	Save->CheckpointName = CheckpointName;
	Save->PlayerLocation = PlayerLocation;
	Save->PlayerRotation = PlayerRotation;

	if (AActor* Mgr = UGameplayStatics::GetActorOfClass(this, ARCObjectiveManager::StaticClass()))
	{
		Save->ObjectiveId = Cast<ARCObjectiveManager>(Mgr)->GetActiveObjectiveId();
	}
	TArray<AActor*> Squad;
	UGameplayStatics::GetAllActorsOfClass(this, ARCCompanionCharacter::StaticClass(), Squad);
	for (AActor* A : Squad)
	{
		if (ARCCompanionCharacter* C = Cast<ARCCompanionCharacter>(A))
		{
			if (C->IsDead())
			{
				Save->DeadCallsigns.Add(C->Callsign);
			}
		}
	}

	if (UGameplayStatics::SaveGameToSlot(Save, SlotName(), 0))
	{
		if (URCProceduralAudio* Audio = GetWorld()->GetSubsystem<URCProceduralAudio>())
		{
			Audio->PlayCheckpointChime();
		}
		OnCheckpointSaved.Broadcast(CheckpointName);
		UE_LOG(LogRC, Log, TEXT("Checkpoint saved: %s (objective %s, %d dead)."),
			*CheckpointName.ToString(), *Save->ObjectiveId.ToString(), Save->DeadCallsigns.Num());
	}
	else
	{
		UE_LOG(LogRC, Error, TEXT("Checkpoint save FAILED: %s"), *CheckpointName.ToString());
	}
}

bool URCSaveSubsystem::HasCheckpoint() const
{
	return UGameplayStatics::DoesSaveGameExist(SlotName(), 0);
}

FName URCSaveSubsystem::GetCheckpointName() const
{
	if (UCCheckpointSave* Save = LoadSlot())
	{
		return Save->CheckpointName;
	}
	return NAME_None;
}

UCCheckpointSave* URCSaveSubsystem::LoadSlot() const
{
	if (!UGameplayStatics::DoesSaveGameExist(SlotName(), 0))
	{
		return nullptr;
	}
	return Cast<UCCheckpointSave>(UGameplayStatics::LoadGameFromSlot(SlotName(), 0));
}

bool URCSaveSubsystem::RespawnFromCheckpoint()
{
	UCCheckpointSave* Save = LoadSlot();
	if (Save == nullptr)
	{
		UE_LOG(LogRC, Warning, TEXT("RespawnFromCheckpoint: no checkpoint slot."));
		return false;
	}
	ARCPlayerCharacter* Player = Cast<ARCPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (Player == nullptr)
	{
		return false;
	}
	Player->RespawnAtCheckpoint(Save->PlayerLocation, Save->PlayerRotation);

	if (AActor* Mgr = UGameplayStatics::GetActorOfClass(this, ARCObjectiveManager::StaticClass()))
	{
		Cast<ARCObjectiveManager>(Mgr)->JumpToObjective(Save->ObjectiveId);
	}

	// Casualties stay dead (permadeath-in-run); the living gather on the wedge.
	GatherLivingSquad(Save->PlayerLocation, Save->PlayerRotation.Yaw);

	OnRespawned.Broadcast(Save->CheckpointName);
	UE_LOG(LogRC, Log, TEXT("Respawned at checkpoint: %s"), *Save->CheckpointName.ToString());
	return true;
}

void URCSaveSubsystem::GatherLivingSquad(const FVector& PlayerLocation, float PlayerYaw) const
{
	TArray<AActor*> Squad;
	UGameplayStatics::GetAllActorsOfClass(this, ARCCompanionCharacter::StaticClass(), Squad);
	const FRotator Yaw(0.0f, PlayerYaw, 0.0f);
	for (AActor* A : Squad)
	{
		ARCCompanionCharacter* C = Cast<ARCCompanionCharacter>(A);
		if (C == nullptr || C->IsDead())
		{
			continue;
		}
		const FVector Slot = PlayerLocation
			+ Yaw.RotateVector(ARCompanionAIController::GetSlotOffsetCm(C->FollowSlot))
			+ FVector(0.0f, 0.0f, 100.0f);
		C->SetActorLocation(Slot, false, nullptr, ETeleportType::TeleportPhysics);
	}
}
