// Ruined City -- trap base (Stage 4, solo-authored).
// All 7 Level-1 traps derive from this: proximity trigger, telegraph window
// (light + label + audio cue, NO asset dependencies), arm/fire/disarm states,
// instant kills via plain TakeDamage(999) (frozen contract), noise emission
// for the horde, coach call-ins, and death-cause tags for the death school.
// Anchors MUST match the S4 contract in RCCoachDirector.h.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RCTrapBase.generated.h"

class UBoxComponent;
class UPointLightComponent;
class UTextRenderComponent;

UENUM(BlueprintType)
enum class ERCTrapKind : uint8
{
	CollapseSlab UMETA(DisplayName = "Collapse Slab"),
	GasPocket    UMETA(DisplayName = "Gas Pocket"),
	GlassField   UMETA(DisplayName = "Glass Field"),
	CanalElectric UMETA(DisplayName = "Canal Electric"),
	Tripwire     UMETA(DisplayName = "Tripwire"),
	CraneLoad    UMETA(DisplayName = "Crane Load"),
	SniperNest   UMETA(DisplayName = "Sniper Nest"),
};

UENUM(BlueprintType)
enum class ERCTrapState : uint8
{
	Idle      UMETA(DisplayName = "Idle"),
	Telegraph UMETA(DisplayName = "Telegraphing"),
	Firing    UMETA(DisplayName = "Firing"),
	Spent     UMETA(DisplayName = "Spent"),
	Disarmed  UMETA(DisplayName = "Disarmed"),
};

UCLASS(Blueprintable)
class MYPROJECT_API ARCTrapBase : public AActor
{
	GENERATED_BODY()

public:
	ARCTrapBase();
	virtual void Tick(float DeltaTime) override;

	/** Trap identity (Traps table id, e.g. TRAP_TRIPWIRE). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	FName TrapId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	ERCTrapKind Kind = ERCTrapKind::Tripwire;

	/** Cause tag written into death payloads (death-school lookup key). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	FName CauseTag = FName(TEXT("Trap"));

	/** Trigger radius in meters (box half-extent). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float TriggerRadiusM = 3.0f;

	/** Telegraph duration before FireTrap (s); the fair-warning window. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float TelegraphS = 1.0f;

	/** Lethal radius in meters (<= trigger; the actual kill zone). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float KillRadiusM = 2.0f;

	/** Noise radius in meters emitted on fire (pulls the horde). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float FireNoiseRadiusM = 25.0f;

	/** Coach event fired on trip (trap_glass etc; NAME_None = silent). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	FName CoachEvent = NAME_None;

	/** One-shot (true) or resetting (false, e.g. pulsing electrics). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	bool bOneShot = true;

	/** Reset delay for non-one-shot traps (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Trap")
	float ResetDelayS = 5.0f;

	UFUNCTION(BlueprintPure, Category = "RC|Trap")
	ERCTrapState GetTrapState() const { return TrapState; }

	/** E-interact disarm hook (tripwire; base returns false = not disarmable). */
	UFUNCTION(BlueprintCallable, Category = "RC|Trap")
	virtual bool TryDisarm();

	/** True while Actor overlaps the trigger box (S5 weapon-spark query for gas). */
	UFUNCTION(BlueprintPure, Category = "RC|Trap")
	bool IsActorInside(AActor* Actor) const;

	/** Force-fire (debug / defense scripting). */
	UFUNCTION(BlueprintCallable, Category = "RC|Trap")
	void ForceFire();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Trap")
	TObjectPtr<UBoxComponent> TriggerBox = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Trap")
	TObjectPtr<UPointLightComponent> TelegraphLight = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Trap")
	TObjectPtr<UTextRenderComponent> TelegraphLabel = nullptr;

	virtual void BeginPlay() override;

	/** Kind-specific kill/interact logic. Base: radial TakeDamage(999). */
	virtual void FireTrap();

	/** Kind-specific telegraph flavor (sound + label text). Base: red pulse. */
	virtual void StartTelegraph();

	/** Victims: player + companions + zombies inside KillRadiusM. */
	void CollectVictims(TArray<AActor*>& OutVictims) const;

	/** Apply the frozen instant-kill through the standard damage path. */
	void KillVictim(AActor* Victim) const;

	/** Telegraph label text per kind (ASCII, max ~24 chars). */
	virtual FString GetTelegraphText() const;

	/** Overlap filter: tripwire lets crouched pawns slide under. */
	virtual bool ShouldTripFor(AActor* OtherActor) const;

	/** Shared disarm teardown (state + visuals off). */
	void SetDisarmed();

private:
	ERCTrapState TrapState = ERCTrapState::Idle;
	float StateTimer = 0.0f;

	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
		const FHitResult& SweepResult);

	void EnterTelegraph();
	void UpdateTelegraphVisual(float Alpha);
};
