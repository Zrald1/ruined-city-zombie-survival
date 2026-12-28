// Ruined City -- companion squad character (Stage 3, solo-authored).
// One of VANCE/MAYA/ROOK/ELENA: Manny-greybox body + jacket color identity,
// HP 100, crouch, permadeath-in-run, D2 heal. The follow brain lives in
// ARCompanionAIController (sibling file); this class owns body, HP, crouch,
// death/casualty, tint, and spawn-slot data. Single-player: no replication.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RCCompanionCharacter.generated.h"

class AActor;
class ARCCompanionCharacter;
class AController;
class UMaterialInstanceDynamic;
class USkeletalMesh;
class UAnimationAsset;
struct FDamageEvent;

/** Casualty feed: spawner/HUD/coach listen for the callsign + location. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnCompanionDied,
	ARCCompanionCharacter*, Companion, FName, Callsign, FVector, DeathLocation);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnCompanionHealthChanged,
	ARCCompanionCharacter*, Companion, float, NewHealth, float, MaxHealth);

UCLASS(Blueprintable)
class MYPROJECT_API ARCCompanionCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ARCCompanionCharacter();

	virtual void BeginPlay() override;

	/** Damage intake: zombies, traps (999), all arrive here. No damage gate. */
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser) override;

	// ---- Identity (frozen S3: callsign + jacket color) ----
	/** VANCE / MAYA / ROOK / ELENA (set by the spawn director). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Squad")
	FName Callsign = NAME_None;

	/** Jacket identity color (VANCE blue, MAYA amber, ROOK teal, ELENA rose). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Squad")
	FLinearColor JacketColor = FLinearColor::Blue;

	/** Wedge slot 0-3 (spawn director assigns; brain maps to offsets). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RC|Squad")
	int32 FollowSlot = 0;

	// ---- Health / casualty ----
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "RC|Squad")
	float Health = 100.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Squad")
	float MaxHealth = 100.0f;

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Squad")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Squad")
	float GetHealthPercent() const { return MaxHealth > 0.0f ? Health / MaxHealth : 0.0f; }

	/** D2 bunker heal (default full restore; no overheal; dead stay dead). */
	UFUNCTION(BlueprintCallable, Category = "RC|Squad")
	void HealToFull();

	/** Heal by amount (medkit sharing hook; S3 uses full heal at D2). */
	UFUNCTION(BlueprintCallable, Category = "RC|Squad")
	void Heal(float Amount);

	// ---- Locomotion tuning (balance-driven, player-matched) ----
	/** Push balance walk/sprint/crouch speeds into CharacterMovement (m->cm). */
	UFUNCTION(BlueprintCallable, Category = "RC|Squad")
	void ApplyLocomotionSpeeds();

	/** True while the brain holds a crouch-sync crouch. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "RC|Squad")
	bool IsSyncCrouched() const;

	// ---- Greybox visual (mesh swap = this ONE var, same as zombies) ----
	/** THE swap var: greybox mannequin now; licensed survivor mesh on import. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Squad|Visual")
	TObjectPtr<USkeletalMesh> BodyMesh = nullptr;

	/** Material vector parameter the jacket tint writes; missing = no-op. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "RC|Squad|Visual")
	FName TintParameterName = TEXT("Tint");

	/** Apply JacketColor (call after changing the tint at runtime). */
	UFUNCTION(BlueprintCallable, Category = "RC|Squad|Visual")
	void ApplyJacketTint();

	/** Socket the player's laser rifle to the weapon bone. */
	void AttachRifle();

	virtual void Tick(float DeltaTime) override;

	// ---- Events ----
	UPROPERTY(BlueprintAssignable, Category = "RC|Squad|Events")
	FOnCompanionDied OnCompanionDied;

	UPROPERTY(BlueprintAssignable, Category = "RC|Squad|Events")
	FOnCompanionHealthChanged OnHealthChanged;

protected:
	/** Ragdoll casualty: stop movement, simulate body, broadcast callsign. */
	void Die(AController* Killer, AActor* DamageCauser, const FDamageEvent& DamageEvent);

private:
	bool bDead = false;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> TintMID = nullptr;

	UPROPERTY()
	TObjectPtr<UAnimationAsset> RifleIdleAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> RifleJogAnim = nullptr;
	UPROPERTY()
	TObjectPtr<UAnimationAsset> CurrentRifleAnim = nullptr;
};
