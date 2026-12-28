// Ruined City replicated run state implementation (Stage 1).
#include "RCGameState.h"
#include "RC.h"
#include "Net/UnrealNetwork.h"

ARCGameState::ARCGameState()
	: CurrentObjectiveIndex(0)
	, SurvivorsAlive(1)
	, bCheckpointReached(false)
{
}

void ARCGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ARCGameState, CurrentObjectiveIndex);
	DOREPLIFETIME(ARCGameState, SurvivorsAlive);
	DOREPLIFETIME(ARCGameState, bCheckpointReached);
}

void ARCGameState::SetCurrentObjective(int32 NewIndex)
{
	if (!HasAuthority())
	{
		UE_LOG(LogRC, Warning, TEXT("SetCurrentObjective called without authority; ignored."));
		return;
	}
	if (CurrentObjectiveIndex != NewIndex)
	{
		CurrentObjectiveIndex = NewIndex;
		OnObjectiveIndexChanged.Broadcast(NewIndex);
	}
}

void ARCGameState::SetSurvivorsAlive(int32 NewCount)
{
	if (!HasAuthority())
	{
		UE_LOG(LogRC, Warning, TEXT("SetSurvivorsAlive called without authority; ignored."));
		return;
	}
	const int32 Clamped = FMath::Clamp(NewCount, 0, 1);
	if (SurvivorsAlive != Clamped)
	{
		SurvivorsAlive = Clamped;
		OnSurvivorsChanged.Broadcast(Clamped);
	}
}

void ARCGameState::SetCheckpointReached(bool bReached)
{
	if (!HasAuthority())
	{
		UE_LOG(LogRC, Warning, TEXT("SetCheckpointReached called without authority; ignored."));
		return;
	}
	bCheckpointReached = bReached;
}

void ARCGameState::OnRep_CurrentObjectiveIndex()
{
	OnObjectiveIndexChanged.Broadcast(CurrentObjectiveIndex);
}

void ARCGameState::OnRep_SurvivorsAlive()
{
	OnSurvivorsChanged.Broadcast(SurvivorsAlive);
}
