// Ruined City -- coach director implementation (Stage 3, solo-authored).
#include "RCCoachDirector.h"

#include "RC.h"
#include "RCCompanionCharacter.h"
#include "RCObjectiveManager.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"

ARCCoachDirector::ARCCoachDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	// CoachTable stays null unless assigned: LoadRows reads Coach.csv at
	// runtime (S2 spawner pattern). A set table always wins over the CSV.
}

void ARCCoachDirector::BeginPlay()
{
	Super::BeginPlay();
	LoadRows();
	BindFeeds();
}

void ARCCoachDirector::LoadRows()
{
	Rows.Reset();
	if (CoachTable == nullptr)
	{
		LoadRowsFromCSV();
		return;
	}
	TArray<FRCCoachRow*> Found;
	CoachTable->GetAllRows<FRCCoachRow>(TEXT("RCCoachDirector"), Found);
	for (FRCCoachRow* R : Found)
	{
		if (R != nullptr)
		{
			Rows.Add(*R);
		}
	}
	UE_LOG(LogRC, Log, TEXT("RCCoachDirector: loaded %d hint rows."), Rows.Num());
}

void ARCCoachDirector::LoadRowsFromCSV()
{
	const FString EditorPath = FPaths::Combine(FPaths::ProjectContentDir(),
		TEXT("RuinedCity/Data/Coach.csv"));
	const FString LoosePath = FPaths::Combine(FPaths::ProjectDir(),
		TEXT("RuinedCity/Data/Coach.csv"));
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
		UE_LOG(LogRC, Warning, TEXT("RCCoachDirector: no Coach.csv; hints disabled (non-blocking)."));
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
	for (int32 L = 1; L < Lines.Num(); ++L)
	{
		if (Lines[L].TrimStartAndEnd().IsEmpty())
		{
			continue;
		}
		TArray<FString> Cells;
		Lines[L].ParseIntoArray(Cells, TEXT(","), false);
		FRCCoachRow Row;
		Row.Id = FName(*Cell(Cells, TEXT("Id")));
		Row.Kind = FName(*Cell(Cells, TEXT("Kind")));
		Row.ZoneX_M = FCString::Atof(*Cell(Cells, TEXT("ZoneX_M")));
		Row.ZoneZ_M = FCString::Atof(*Cell(Cells, TEXT("ZoneZ_M")));
		Row.ZoneR_M = FCString::Atof(*Cell(Cells, TEXT("ZoneR_M")));
		Row.Mode = FName(*Cell(Cells, TEXT("Mode")));
		if (Row.Mode.IsNone())
		{
			Row.Mode = FName(TEXT("enter"));
		}
		Row.TimeS = FCString::Atof(*Cell(Cells, TEXT("TimeS")));
		Row.ObjectiveId = FName(*Cell(Cells, TEXT("ObjectiveId")));
		Row.ObjectivePhase = FName(*Cell(Cells, TEXT("ObjectivePhase")));
		Row.EventName = FName(*Cell(Cells, TEXT("EventName")));
		Row.Cond = FName(*Cell(Cells, TEXT("Cond")));
		if (Row.Cond.IsNone())
		{
			Row.Cond = FName(TEXT("none"));
		}
		Row.RepeatS = FCString::Atof(*Cell(Cells, TEXT("RepeatS")));
		Row.Speaker = Cell(Cells, TEXT("Speaker"));
		Row.Text = Cell(Cells, TEXT("Text"));
		if (!Row.Id.IsNone())
		{
			Rows.Add(Row);
		}
	}
	UE_LOG(LogRC, Log, TEXT("RCCoachDirector: %d hints from %s."), Rows.Num(), *UsedPath);
}

void ARCCoachDirector::BindFeeds()
{
	// Lazy: companions spawn with the director, which may come after us.
	EnsureFeedsBound();
}

void ARCCoachDirector::EnsureFeedsBound()
{
	if (!bManagerBound)
	{
		if (AActor* Mgr = UGameplayStatics::GetActorOfClass(this, ARCObjectiveManager::StaticClass()))
		{
			if (ARCObjectiveManager* M = Cast<ARCObjectiveManager>(Mgr))
			{
				M->OnObjectiveStarted.AddDynamic(this, &ARCCoachDirector::HandleObjectiveStarted);
				M->OnObjectiveCompleted.AddDynamic(this, &ARCCoachDirector::HandleObjectiveCompleted);
				bManagerBound = true;
			}
		}
	}
	TArray<AActor*> Squad;
	UGameplayStatics::GetAllActorsOfClass(this, ARCCompanionCharacter::StaticClass(), Squad);
	for (AActor* A : Squad)
	{
		ARCCompanionCharacter* C = Cast<ARCCompanionCharacter>(A);
		if (C != nullptr && !BoundCompanions.Contains(C))
		{
			C->OnCompanionDied.AddDynamic(this, &ARCCoachDirector::HandleCompanionDied);
			BoundCompanions.Add(C);
		}
	}
	if (!bPlayerBound)
	{
		if (ARCPlayerCharacter* P = Cast<ARCPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			P->OnPlayerDied.AddDynamic(this, &ARCCoachDirector::HandlePlayerDied);
			bPlayerBound = true;
		}
	}
}

bool ARCCoachDirector::CondPasses(const FRCCoachRow& Row, bool bPlayerHidden) const
{
	if (Row.Cond == FName(TEXT("hidden")))
	{
		return bPlayerHidden;
	}
	if (Row.Cond == FName(TEXT("open")))
	{
		return !bPlayerHidden;
	}
	return true;
}

void ARCCoachDirector::TryFire(const FRCCoachRow& Row)
{
	if (Row.Id.IsNone())
	{
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Row.RepeatS < 0.0f)
	{
		// Always-fire rows (H22 death screen): no gate at all.
	}
	else if (Row.RepeatS == 0.0f)
	{
		if (FiredOnce.Contains(Row.Id))
		{
			return;
		}
		FiredOnce.Add(Row.Id);
	}
	else
	{
		const float* Last = LastFiredTime.Find(Row.Id);
		if (Last != nullptr && Now - *Last < Row.RepeatS)
		{
			return;
		}
		LastFiredTime.Add(Row.Id, Now);
	}
	OnCoachLine.Broadcast(Row.Speaker, Row.Text);
	UE_LOG(LogRC, Log, TEXT("Coach %s: %s"), *Row.Id.ToString(), *Row.Text);
}

void ARCCoachDirector::PollFirstEvents()
{
	ARCPlayerCharacter* P = Cast<ARCPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (P == nullptr)
	{
		return;
	}
	// Latch once-only first_* events; repeating polls (loud, low_stamina) pass
	// through TryFire every tick and let the re-arm timer gate them.
	auto Latch = [this](FName E, bool bNow) -> bool
	{
		if (!bNow || EventsSeen.Contains(E))
		{
			return false;
		}
		EventsSeen.Add(E);
		return true;
	};
	const bool bSprint = Latch(FName(TEXT("first_sprint")), P->IsSprinting());
	const bool bHiddenFirst = Latch(FName(TEXT("first_hidden")), P->IsHiddenFromAI());
	const bool bLoud = P->IsLoud();
	const bool bLowStam = P->GetStaminaPercent() < 0.25f;
	const bool bPlayerHidden = P->IsHiddenFromAI();
	for (const FRCCoachRow& Row : Rows)
	{
		if (Row.Kind != FName(TEXT("event")))
		{
			continue;
		}
		const bool bTrigger =
			(Row.EventName == FName(TEXT("first_sprint")) && bSprint) ||
			(Row.EventName == FName(TEXT("first_hidden")) && bHiddenFirst) ||
			(Row.EventName == FName(TEXT("loud")) && bLoud) ||
			(Row.EventName == FName(TEXT("low_stamina")) && bLowStam);
		if (bTrigger && CondPasses(Row, bPlayerHidden))
		{
			TryFire(Row);
		}
	}
}

void ARCCoachDirector::FireCoachEvent(FName EventName)
{
	if (EventName.IsNone())
	{
		return;
	}
	ARCPlayerCharacter* P = Cast<ARCPlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const bool bPlayerHidden = P != nullptr && P->IsHiddenFromAI();
	for (const FRCCoachRow& Row : Rows)
	{
		if (Row.Kind == FName(TEXT("event")) && Row.EventName == EventName && CondPasses(Row, bPlayerHidden))
		{
			TryFire(Row);
		}
	}
}

void ARCCoachDirector::HandleObjectiveStarted(FName ObjectiveId)
{
	for (const FRCCoachRow& Row : Rows)
	{
		if (Row.Kind == FName(TEXT("objective")) && Row.ObjectiveId == ObjectiveId
			&& Row.ObjectivePhase == FName(TEXT("started")))
		{
			TryFire(Row);
		}
	}
}

void ARCCoachDirector::HandleObjectiveCompleted(FName ObjectiveId)
{
	for (const FRCCoachRow& Row : Rows)
	{
		if (Row.Kind == FName(TEXT("objective")) && Row.ObjectiveId == ObjectiveId
			&& Row.ObjectivePhase == FName(TEXT("completed")))
		{
			TryFire(Row);
		}
	}
}

void ARCCoachDirector::HandleCompanionDied(ARCCompanionCharacter* Companion, FName Callsign, FVector DeathLocation)
{
	(void)Companion;
	(void)Callsign;
	(void)DeathLocation;
	FireCoachEvent(FName(TEXT("companion_down")));
}

void ARCCoachDirector::HandlePlayerDied(const FRCDeathPayload& Payload)
{
	(void)Payload;
	FireCoachEvent(FName(TEXT("player_died")));
}

void ARCCoachDirector::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Rows.IsEmpty())
	{
		return;
	}
	EnsureFeedsBound();
	ElapsedS += DeltaTime;
	PollFirstEvents();

	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!IsValid(Player))
	{
		return;
	}
	ARCPlayerCharacter* P = Cast<ARCPlayerCharacter>(Player);
	const bool bPlayerHidden = P != nullptr && P->IsHiddenFromAI();
	for (const FRCCoachRow& Row : Rows)
	{
		if (Row.Kind == FName(TEXT("time")))
		{
			if (ElapsedS >= Row.TimeS && CondPasses(Row, bPlayerHidden))
			{
				TryFire(Row);
			}
			continue;
		}
		if (Row.Kind != FName(TEXT("zone")) && Row.Kind != FName(TEXT("sector")))
		{
			continue;
		}
		const FVector Center = ARCObjectiveManager::LayoutMetersToWorld(Row.ZoneX_M, Row.ZoneZ_M);
		const float DistM = FVector::Dist2D(Player->GetActorLocation(), Center) / 100.0f;
		const bool bInside = DistM <= Row.ZoneR_M;
		const bool bWas = InsideZones.Contains(Row.Id);
		if (bInside && !bWas)
		{
			InsideZones.Add(Row.Id);
			if (Row.Mode == FName(TEXT("enter")) && CondPasses(Row, bPlayerHidden))
			{
				TryFire(Row);
			}
		}
		else if (!bInside && bWas)
		{
			InsideZones.Remove(Row.Id);
			if (Row.Mode == FName(TEXT("exit")) && CondPasses(Row, bPlayerHidden))
			{
				TryFire(Row);
			}
		}
	}
}
