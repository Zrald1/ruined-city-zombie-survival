// Ruined City -- objective manager implementation (Stage 3, solo-authored).
#include "RCObjectiveManager.h"

#include "RC.h"
#include "RCNoiseSubsystem.h"
#include "RCNoiseTypes.h"
#include "RCProceduralAudio.h"
#include "RCObjectiveMarker.h"
#include "RCSpawnDirector.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"

ARCObjectiveManager::ARCObjectiveManager()
{
	PrimaryActorTick.bCanEverTick = true;
	// ObjectiveTable stays null unless assigned: LoadChain reads Objectives.csv
	// at runtime (S2 spawner pattern). A set table always wins over the CSV.
}

void ARCObjectiveManager::BeginPlay()
{
	Super::BeginPlay();
	LoadChain();

	// Kill-credit feed: the spawn director owns zombie death reporting.
	// Lazy-bound (see Tick): the director may spawn after this manager.
	EnsureDirectorBound();

	Marker = GetWorld()->SpawnActor<ARCObjectiveMarker>();
	if (!Chain.IsEmpty())
	{
		StartObjective(Chain[0]);
	}
	else
	{
		UE_LOG(LogRC, Error, TEXT("RCObjectiveManager: objective chain is EMPTY (missing DT_Objectives?)."));
		if (Marker != nullptr)
		{
			Marker->ClearTarget();
		}
	}
}

FVector ARCObjectiveManager::LayoutMetersToWorld(float X_M, float Z_M)
{
	// MUST match gen_ruined_city.py three_to_ue: UE_X = south * 100,
	// UE_Y = east * 100. Marker floats 1 m above ground.
	return FVector(Z_M * 100.0f, X_M * 100.0f, 100.0f);
}

void ARCObjectiveManager::EnsureDirectorBound()
{
	if (Director != nullptr)
	{
		return;
	}
	if (AActor* Found = UGameplayStatics::GetActorOfClass(this, ARCSpawnDirector::StaticClass()))
	{
		Director = Cast<ARCSpawnDirector>(Found);
		if (Director != nullptr)
		{
			Director->OnZombieDied.AddDynamic(this, &ARCObjectiveManager::HandleZombieDied);
			UE_LOG(LogRC, Log, TEXT("RCObjectiveManager: kill-credit feed bound."));
		}
	}
}

void ARCObjectiveManager::LoadChain()
{
	Chain.Reset();
	if (ObjectiveTable == nullptr)
	{
		LoadChainFromCSV();
		return;
	}
	TArray<FRCObjectiveRow*> Rows;
	ObjectiveTable->GetAllRows<FRCObjectiveRow>(TEXT("RCObjectiveManager"), Rows);
	// Walk NextId from the first row so CSV order never matters.
	if (!Rows.IsEmpty() && Rows[0] != nullptr)
	{
		TSet<FName> Seen;
		const FRCObjectiveRow* Cursor = Rows[0];
		while (Cursor != nullptr && !Seen.Contains(Cursor->Id))
		{
			Seen.Add(Cursor->Id);
			Chain.Add(*Cursor);
			Cursor = Cursor->NextId.IsNone() ? nullptr : ObjectiveTable->FindRow<FRCObjectiveRow>(Cursor->NextId, TEXT("RCObjectiveManager"));
		}
	}
}

void ARCObjectiveManager::LoadChainFromCSV()
{
	// Runtime CSV (same dual-path pattern as the S2 horde loader): editor
	// Content dir first, packaged loose copy next to the exe second.
	const FString EditorPath = FPaths::Combine(FPaths::ProjectContentDir(),
		TEXT("RuinedCity/Data/Objectives.csv"));
	const FString LoosePath = FPaths::Combine(FPaths::ProjectDir(),
		TEXT("RuinedCity/Data/Objectives.csv"));
	FString Content;
	FString UsedPath;
	if (FFileHelper::LoadFileToString(Content, *EditorPath))
	{
		UsedPath = EditorPath;
	}
	else if (FFileHelper::LoadFileToString(Content, *LoosePath))
	{
		UsedPath = LoosePath;
	}
	else
	{
		UE_LOG(LogRC, Error, TEXT("RCObjectiveManager: no Objectives.csv found."));
		return;
	}
	// Strip a UTF-8 BOM so the first header cell parses cleanly.
	if (Content.StartsWith(TEXT("\uFEFF")))
	{
		Content.RightChopInline(1);
	}
	TArray<FString> Lines;
	Content.ParseIntoArrayLines(Lines);
	if (Lines.Num() < 2)
	{
		return;
	}
	TArray<FString> Header;
	// cullEmpty MUST be false: empty middle cells hold column positions.
	Lines[0].ParseIntoArray(Header, TEXT(","), false);
	TMap<FString, int32> Col;
	for (int32 I = 0; I < Header.Num(); ++I)
	{
		Col.Add(Header[I].TrimStartAndEnd(), I);
	}
	auto Cell = [&](const TArray<FString>& Cells, const TCHAR* Name) -> FString
	{
		const int32* Idx = Col.Find(Name);
		if (Idx != nullptr && Cells.IsValidIndex(*Idx))
		{
			return Cells[*Idx].TrimStartAndEnd();
		}
		return FString();
	};
	TArray<FRCObjectiveRow> Parsed;
	for (int32 L = 1; L < Lines.Num(); ++L)
	{
		if (Lines[L].TrimStartAndEnd().IsEmpty())
		{
			continue;
		}
		TArray<FString> Cells;
		Lines[L].ParseIntoArray(Cells, TEXT(","), false);
		FRCObjectiveRow Row;
		Row.Id = FName(*Cell(Cells, TEXT("Id")));
		Row.Title = FText::FromString(Cell(Cells, TEXT("Title")));
		Row.Hint = FText::FromString(Cell(Cells, TEXT("Hint")));
		Row.HordeId = FName(*Cell(Cells, TEXT("HordeId")));
		Row.TargetX_M = FCString::Atof(*Cell(Cells, TEXT("TargetX_M")));
		Row.TargetZ_M = FCString::Atof(*Cell(Cells, TEXT("TargetZ_M")));
		Row.RadiusM = FCString::Atof(*Cell(Cells, TEXT("RadiusM")));
		Row.KillCount = FCString::Atoi(*Cell(Cells, TEXT("KillCount")));
		Row.HoldTimeS = FCString::Atof(*Cell(Cells, TEXT("HoldTimeS")));
		Row.NextId = FName(*Cell(Cells, TEXT("NextId")));
		if (!Row.Id.IsNone())
		{
			Parsed.Add(Row);
		}
	}
	if (Parsed.IsEmpty())
	{
		return;
	}
	// Walk NextId from the first row so CSV order never matters.
	TSet<FName> Seen;
	const FRCObjectiveRow* Cursor = &Parsed[0];
	while (Cursor != nullptr && !Seen.Contains(Cursor->Id))
	{
		Seen.Add(Cursor->Id);
		Chain.Add(*Cursor);
		const FName Next = Cursor->NextId;
		Cursor = nullptr;
		if (!Next.IsNone())
		{
			for (const FRCObjectiveRow& R : Parsed)
			{
				if (R.Id == Next)
				{
					Cursor = &R;
					break;
				}
			}
		}
	}
	UE_LOG(LogRC, Log, TEXT("RCObjectiveManager: %d objectives from %s."), Chain.Num(), *UsedPath);
}

const FRCObjectiveRow* ARCObjectiveManager::FindRow(FName Id) const
{
	for (const FRCObjectiveRow& Row : Chain)
	{
		if (Row.Id == Id)
		{
			return &Row;
		}
	}
	return nullptr;
}

bool ARCObjectiveManager::GetActiveRow(FRCObjectiveRow& OutRow) const
{
	if (const FRCObjectiveRow* Row = FindRow(ActiveObjectiveId))
	{
		OutRow = *Row;
		return true;
	}
	return false;
}

void ARCObjectiveManager::StartObjective(const FRCObjectiveRow& Row)
{
	ActiveObjectiveId = Row.Id;
	KillsCredited = 0;
	HoldAccumS = 0.0f;
	bDefenseWaveFired = false;
	if (Marker != nullptr)
	{
		Marker->SetTarget(LayoutMetersToWorld(Row.TargetX_M, Row.TargetZ_M), Row.Title.ToString());
	}
	OnObjectiveStarted.Broadcast(Row.Id);
	UE_LOG(LogRC, Log, TEXT("Objective started: %s"), *Row.Id.ToString());
}

void ARCObjectiveManager::CompleteActive()
{
	FRCObjectiveRow Row;
	if (!GetActiveRow(Row))
	{
		return;
	}
	OnObjectiveCompleted.Broadcast(Row.Id);
	UE_LOG(LogRC, Log, TEXT("Objective complete: %s"), *Row.Id.ToString());

	// Row side effects (the ONLY code keyed by Id; everything else is data).
	if (Row.Id == FName(TEXT("activate_alarm")))
	{
		if (URCNoiseSubsystem* Noise = GetWorld()->GetSubsystem<URCNoiseSubsystem>())
		{
			// Yard alarm: 38 m full-intensity Alarm (vault-alarm contract).
			Noise->EmitNoise(LayoutMetersToWorld(Row.TargetX_M, Row.TargetZ_M), 38.0f, 1.0f, ERCNoiseSource::Alarm);
		}
		if (URCProceduralAudio* Audio = GetWorld()->GetSubsystem<URCProceduralAudio>())
		{
			Audio->PlaySiren(LayoutMetersToWorld(Row.TargetX_M, Row.TargetZ_M));
		}
	}

	// D2 rally cry: companions regroup when the alarm objective lands.
	if (Row.Id == FName(TEXT("activate_alarm")) && Director != nullptr)
	{
		Director->RequestSquadRegroup();
	}

	if (Row.NextId.IsNone())
	{
		ActiveObjectiveId = NAME_None;
		if (Marker != nullptr)
		{
			Marker->ClearTarget();
		}
		OnChainFinished.Broadcast(Row.Id);
		return;
	}
	if (const FRCObjectiveRow* Next = FindRow(Row.NextId))
	{
		StartObjective(*Next);
	}
	else
	{
		UE_LOG(LogRC, Error, TEXT("RCObjectiveManager: NextId %s not found; chain halted."), *Row.NextId.ToString());
		ActiveObjectiveId = NAME_None;
	}
}

void ARCObjectiveManager::HandleZombieDied(AActor* Zombie, FName HordeId, FVector DeathLocation)
{
	(void)Zombie;
	FRCObjectiveRow Row;
	if (!GetActiveRow(Row) || Row.KillCount <= 0)
	{
		return;
	}
	if (!Row.HordeId.IsNone() && HordeId != Row.HordeId)
	{
		return;
	}
	const float DistM = FVector::Dist2D(DeathLocation, LayoutMetersToWorld(Row.TargetX_M, Row.TargetZ_M)) / 100.0f;
	if (DistM <= Row.RadiusM)
	{
		++KillsCredited;
	}
}

float ARCObjectiveManager::GetProgress01() const
{
	FRCObjectiveRow Row;
	if (!FindRow(ActiveObjectiveId))
	{
		return 1.0f;
	}
	Row = *FindRow(ActiveObjectiveId);
	if (Row.KillCount > 0)
	{
		return FMath::Clamp(static_cast<float>(KillsCredited) / static_cast<float>(Row.KillCount), 0.0f, 1.0f);
	}
	if (Row.HoldTimeS > 0.0f)
	{
		return FMath::Clamp(HoldAccumS / Row.HoldTimeS, 0.0f, 1.0f);
	}
	return 0.0f;
}

bool ARCObjectiveManager::JumpToObjective(FName Id)
{
	if (const FRCObjectiveRow* Row = FindRow(Id))
	{
		StartObjective(*Row);
		return true;
	}
	UE_LOG(LogRC, Warning, TEXT("RCObjectiveManager: JumpToObjective %s unknown."), *Id.ToString());
	return false;
}

void ARCObjectiveManager::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	EnsureDirectorBound();
	FRCObjectiveRow Row;
	if (!GetActiveRow(Row))
	{
		return;
	}
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!IsValid(Player))
	{
		return;
	}
	const FVector Target = LayoutMetersToWorld(Row.TargetX_M, Row.TargetZ_M);
	const float DistM = FVector::Dist2D(Player->GetActorLocation(), Target) / 100.0f;
	const bool bInside = DistM <= Row.RadiusM;

	if (Row.KillCount > 0)
	{
		// Kill-gated: progress comes from HandleZombieDied; arrival not required.
		if (KillsCredited >= Row.KillCount)
		{
			CompleteActive();
		}
		return;
	}
	if (Row.HoldTimeS > 0.0f)
	{
		if (bInside)
		{
			if (!bDefenseWaveFired && Director != nullptr)
			{
				bDefenseWaveFired = true;
				Director->TriggerDefenseWave(Target, 8, 6.0f);
			}
			HoldAccumS += DeltaTime;
			if (HoldAccumS >= Row.HoldTimeS)
			{
				CompleteActive();
			}
		}
		return;
	}
	if (bInside)
	{
		CompleteActive();
	}
}
