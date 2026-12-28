// Ruined City -- drip-feed coach director (Stage 3, solo-authored).
// Plays the H1-H22 hint table from DT_Coach (imported from Coach.csv at S5).
// Kinds: zone/sector (enter/exit a layout-meters circle), time (elapsed s),
// objective (id + started/completed), event (polled first_* + external hooks).
// External systems fire named events through FireCoachEvent (S4 traps call it
// with trap_glass etc; the S5 weapon calls it with weapon_empty).
//
// S4 CONTRACT: trap proximity hints assume these anchors (layout meters,
// east X / south Z): wire (210,160), crane (270,150), slab (30,90),
// canal electrics (150,210), gas rim (90,30), glass (90,150).
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameFramework/Actor.h"
#include "RCPlayerCharacter.h"
#include "RCCoachDirector.generated.h"

class ARCCompanionCharacter;
class UDataTable;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnCoachLine, FString, Speaker, FString, Text);

USTRUCT(BlueprintType)
struct MYPROJECT_API FRCCoachRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	FName Id = NAME_None;

	/** zone, sector, time, objective, event. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	FName Kind = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	float ZoneX_M = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	float ZoneZ_M = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	float ZoneR_M = 0.0f;

	/** Zones only: enter or exit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	FName Mode = FName(TEXT("enter"));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	float TimeS = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	FName ObjectiveId = NAME_None;

	/** started or completed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	FName ObjectivePhase = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	FName EventName = NAME_None;

	/** none, hidden (player HIDDEN only), open (player NOT hidden only). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	FName Cond = FName(TEXT("none"));

	/** 0 = once ever; >0 = re-arm after this many seconds; <0 = every trigger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	float RepeatS = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	FString Speaker;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	FString Text;
};

UCLASS()
class MYPROJECT_API ARCCoachDirector : public AActor
{
	GENERATED_BODY()

public:
	ARCCoachDirector();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Coach")
	TObjectPtr<UDataTable> CoachTable = nullptr;

	/** Loaded hint-row count (smoke assertion + S5 HUD). */
	UFUNCTION(BlueprintPure, Category = "RC|Coach")
	int32 GetHintCount() const { return Rows.Num(); }

	/** External event hook: traps, weapon, death screen fire named events. */
	UFUNCTION(BlueprintCallable, Category = "RC|Coach")
	void FireCoachEvent(FName EventName);

	/** HUD toast queue subscribes here (S5). */
	UPROPERTY(BlueprintAssignable, Category = "RC|Coach")
	FOnCoachLine OnCoachLine;

private:
	TArray<FRCCoachRow> Rows;
	TSet<FName> FiredOnce;
	TMap<FName, float> LastFiredTime;
	TSet<FName> InsideZones; // Zone rows the player is currently inside.
	TSet<FName> EventsSeen; // first_* latch set.
	TSet<TWeakObjectPtr<ARCCompanionCharacter>> BoundCompanions;
	bool bManagerBound = false;
	bool bPlayerBound = false;
	float ElapsedS = 0.0f;

	void LoadRows();
	void LoadRowsFromCSV();
	void EnsureFeedsBound();
	void BindFeeds();
	bool CondPasses(const FRCCoachRow& Row, bool bHidden) const;
	void TryFire(const FRCCoachRow& Row);
	void PollFirstEvents();

	UFUNCTION()
	void HandleObjectiveStarted(FName ObjectiveId);
	UFUNCTION()
	void HandleObjectiveCompleted(FName ObjectiveId);
	UFUNCTION()
	void HandleCompanionDied(ARCCompanionCharacter* Companion, FName Callsign, FVector DeathLocation);
	UFUNCTION()
	void HandlePlayerDied(const FRCDeathPayload& Payload);
};
