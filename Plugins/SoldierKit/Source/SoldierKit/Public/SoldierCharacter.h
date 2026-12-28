#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "InputActionValue.h"
#include "WeaponLogic.h"
#include "SoldierCharacter.generated.h"

class UInputAction; class UInputMappingContext; class USpringArmComponent;
class UCameraComponent; class UStaticMeshComponent; class UAnimMontage; class UAnimationAsset;

USTRUCT(BlueprintType)
struct FSoldierWeapon
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FString Name;
    UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Mesh = nullptr;
    UPROPERTY(EditAnywhere) float Damage = 25.f;
    UPROPERTY(EditAnywhere) int32 Pellets = 1;
    UPROPERTY(EditAnywhere) float SpreadDeg = 1.f;
    UPROPERTY(EditAnywhere) bool bAutomatic = false;
    UPROPERTY(EditAnywhere) int32 MagSize = 30;
    UPROPERTY(EditAnywhere) int32 Reserve = 90;
    UPROPERTY(EditAnywhere) float FireInterval = 0.1f;
    UPROPERTY(EditAnywhere) float ReloadTime = 2.f;
};

UCLASS()
class ASoldierCharacter : public ACharacter
{
    GENERATED_BODY()
public:
    ASoldierCharacter();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void NotifyControllerChanged() override;
    virtual void OnJumped_Implementation() override;
    virtual void Landed(const FHitResult& Hit) override;
    virtual float TakeDamage(float Amount, struct FDamageEvent const& Event, AController* InstigatedBy, AActor* Causer) override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Soldier") TArray<FSoldierWeapon> Weapons;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Soldier") float Health = 100.f;
    UPROPERTY(EditAnywhere, Category="Soldier") float WalkSpeed = 350.f;
    UPROPERTY(EditAnywhere, Category="Soldier") float RunSpeed = 700.f;
    // Optional. If unset, roll and flip rotate the whole mesh instead.
    UPROPERTY(EditAnywhere, Category="Soldier|Anim") TObjectPtr<UAnimMontage> RollMontage;
    UPROPERTY(EditAnywhere, Category="Soldier|Anim") TObjectPtr<UAnimMontage> FlipMontage;
    UPROPERTY(EditAnywhere, Category="Soldier|Anim") TObjectPtr<UAnimMontage> FireMontage;
    UPROPERTY(EditAnywhere, Category="Soldier|Anim") TObjectPtr<UAnimMontage> ReloadMontage;

    FString GetCurrentWeaponName() const { return Weapons.IsValidIndex(Current) ? Weapons[Current].Name : TEXT(""); }
    int32 GetCurrentMag() const { return States.IsValidIndex(Current) ? States[Current].Mag : 0; }
    int32 GetCurrentMagSize() const { return States.IsValidIndex(Current) ? States[Current].MagSize : 0; }
    int32 GetCurrentReserve() const { return States.IsValidIndex(Current) ? States[Current].Reserve : 0; }
    bool IsWeaponReloading() const { return States.IsValidIndex(Current) ? States[Current].IsReloading() : false; }
    bool IsAiming() const { return bAiming; }
    float GetHitmarkerTimer() const { return HitmarkerTimer; }

private:
    enum class EMove : uint8 { Normal, Roll, Slide, Mantle, Dead };
    EMove Move = EMove::Normal;
    float MoveTime = 0.f, SpinTime = 0.f, SpinDuration = 0.f;
    FVector RollDir, SpinAxis, MantleFrom, MantleTo;
    FVector2D MoveInput = FVector2D::ZeroVector;
    bool bFiring = false, bShotPending = false, bAiming = false;
    float HitmarkerTimer = 0.f;
    int32 Current = 0;
    TArray<FWeaponState> States;

    UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Gun;
    UPROPERTY() TObjectPtr<UStaticMesh> PlaceholderGun;
    UPROPERTY() TObjectPtr<UAnimationAsset> RifleIdleAnim;
    UPROPERTY() TObjectPtr<UAnimationAsset> RifleJogAnim;
    UPROPERTY() TObjectPtr<UAnimationAsset> CurrentRifleAnim;
    UPROPERTY(Transient) TObjectPtr<UInputMappingContext> Mapping;
    UPROPERTY(Transient) TMap<FName, TObjectPtr<UInputAction>> Actions;
    FName HandBone;

    void BuildInput();
    void DoMove(const FInputActionValue& V);
    void StopMove(const FInputActionValue& V);
    void DoLook(const FInputActionValue& V);
    void DoJump();
    void RunOn();  void RunOff();
    void FireOn(); void FireOff();
    void AimOn();  void AimOff();
    void Reload(); void NextWeapon();
    void SelectWeapon(int32 Index);
    void SelectRifle()   { SelectWeapon(0); }
    void SelectPistol()  { SelectWeapon(1); }
    void SelectShotgun() { SelectWeapon(2); }
    void Roll();   void SlideOrCrouch();
    void EndSlide();
    bool TryMantle();
    bool TryWallJump();
    void Shoot();
    void EquipVisual();
    void PoseGunOnHands();
    void StartSpin(const FVector& LocalAxis, float Duration, UAnimMontage* Montage);
    void UpdateSpin(float Dt);
};
