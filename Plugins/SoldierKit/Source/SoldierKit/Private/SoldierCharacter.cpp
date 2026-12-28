#include "SoldierCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimationAsset.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "DrawDebugHelpers.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"

ASoldierCharacter::ASoldierCharacter()
{
    PrimaryActorTick.bCanEverTick = true;
    GetCapsuleComponent()->InitCapsuleSize(35.f, 90.f);
    bUseControllerRotationYaw = true;

    // Default body: UE Manny until a dedicated soldier mesh is imported.
    // (A 98 cm glTF soldier model would use scale 1.84 and face +Y instead.)
    GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -90), FRotator(0, -90, 0));
    GetMesh()->SetRelativeScale3D(FVector(1.0f));
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> MannyMesh(
        TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
    if (MannyMesh.Succeeded())
    {
        GetMesh()->SetSkeletalMesh(MannyMesh.Object);
    }

    UCharacterMovementComponent* M = GetCharacterMovement();
    M->NavAgentProps.bCanCrouch = true;
    M->JumpZVelocity = 520.f;
    M->AirControl = 0.4f;
    M->MaxWalkSpeed = WalkSpeed;
    JumpMaxCount = 2;

    Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
    Boom->SetupAttachment(RootComponent);
    Boom->TargetArmLength = 320.f;
    Boom->SocketOffset = FVector(0, 60, 70);
    Boom->bUsePawnControlRotation = true;
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);

    Gun = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gun"));
    Gun->SetupAttachment(RootComponent);
    Gun->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    PlaceholderGun = Cube.Object;

    auto Add = [this](const TCHAR* N, float Dmg, int32 Pel, float Spread, bool bAuto, int32 Mag, int32 Res, float Rate, float Rel)
    {
        FSoldierWeapon W;
        W.Name = N; W.Damage = Dmg; W.Pellets = Pel; W.SpreadDeg = Spread; W.bAutomatic = bAuto;
        W.MagSize = Mag; W.Reserve = Res; W.FireInterval = Rate; W.ReloadTime = Rel;
        Weapons.Add(W);
    };
    Add(TEXT("Rifle"),   25.f, 1, 1.5f, true,  30, 120, 0.1f,  2.0f);
    Add(TEXT("Pistol"),  34.f, 1, 1.0f, false, 12, 60,  0.25f, 1.3f);
    Add(TEXT("Shotgun"), 14.f, 8, 6.0f, false, 8,  32,  0.8f,  2.5f);
    // Default rifle visual: the project's laser rifle instead of the cube.
    static ConstructorHelpers::FObjectFinder<UStaticMesh> LaserRifle(
        TEXT("/Game/RuinedCity/Weapons/LaserRifle/sci-fi_laser_rifle_3d_model/StaticMeshes/sci-fi_laser_rifle_3d_model.sci-fi_laser_rifle_3d_model"));
    if (LaserRifle.Succeeded() && Weapons.Num() > 0)
    {
        Weapons[0].Mesh = LaserRifle.Object;
    }
}

void ASoldierCharacter::BeginPlay()
{
    Super::BeginPlay();
    for (const FSoldierWeapon& W : Weapons)
    {
        FWeaponState S;
        S.MagSize = S.Mag = W.MagSize; S.Reserve = W.Reserve;
        S.Interval = W.FireInterval; S.ReloadTime = W.ReloadTime;
        States.Add(S);
    }
    // Importers may keep or replace the ':' in "mixamorig:RightHand", so match the ending.
    const TArray<FName> Bones = GetMesh()->GetAllSocketNames();
    for (const FName& B : Bones)
        if (B.ToString().EndsWith(TEXT("RightHand")) || B == TEXT("hand_r")) { HandBone = B; break; }
    EquipVisual();
    // Rifle-hold idle so the placeholder body is not a T-pose; jog swap in Tick.
    RifleIdleAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
        TEXT("/Game/Characters/Mannequins/Anims/Rifle/MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS")));
    RifleJogAnim = Cast<UAnimationAsset>(StaticLoadObject(UAnimationAsset::StaticClass(), nullptr,
        TEXT("/Game/Characters/Mannequins/Anims/Rifle/MF_Rifle_Jog_Fwd.MF_Rifle_Jog_Fwd")));
    if (RifleIdleAnim)
    {
        GetMesh()->PlayAnimation(RifleIdleAnim, true);
        CurrentRifleAnim = RifleIdleAnim;
    }
}

void ASoldierCharacter::BuildInput()
{
    if (Mapping) return;
    Mapping = NewObject<UInputMappingContext>(this);
    auto Make = [this](FName N, EInputActionValueType T)
    {
        UInputAction* A = NewObject<UInputAction>(this);
        A->ValueType = T;
        Actions.Add(N, A);
        return A;
    };
    UInputAction* MoveA = Make("Move", EInputActionValueType::Axis2D);
    // X = right, Y = forward
    auto Key = [this, MoveA](FKey K, bool bForward, bool bNegate)
    {
        FEnhancedActionKeyMapping& Map = Mapping->MapKey(MoveA, K);
        if (bForward) Map.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));
        if (bNegate) Map.Modifiers.Add(NewObject<UInputModifierNegate>(this));
    };
    Key(EKeys::W, true, false); Key(EKeys::S, true, true);
    Key(EKeys::D, false, false); Key(EKeys::A, false, true);
    Mapping->MapKey(Make("Look", EInputActionValueType::Axis2D), EKeys::Mouse2D);

    const TPair<const TCHAR*, FKey> Buttons[] = {
        {TEXT("Jump"), EKeys::SpaceBar}, {TEXT("Run"), EKeys::LeftShift}, {TEXT("Fire"), EKeys::LeftMouseButton},
        {TEXT("Aim"), EKeys::RightMouseButton}, {TEXT("Reload"), EKeys::R}, {TEXT("Next"), EKeys::Q},
        {TEXT("Slot1"), EKeys::One}, {TEXT("Slot2"), EKeys::Two}, {TEXT("Slot3"), EKeys::Three},
        {TEXT("Roll"), EKeys::LeftAlt}, {TEXT("Slide"), EKeys::C} };
    for (const auto& B : Buttons)
        Mapping->MapKey(Make(B.Key, EInputActionValueType::Boolean), B.Value);
}

void ASoldierCharacter::NotifyControllerChanged()
{
    Super::NotifyControllerChanged();
    BuildInput();
    if (APlayerController* PC = Cast<APlayerController>(Controller))
        if (auto* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
            Sub->AddMappingContext(Mapping, 0);
}

void ASoldierCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    BuildInput();
    UEnhancedInputComponent* E = Cast<UEnhancedInputComponent>(Input);
    if (!E) { UE_LOG(LogTemp, Error, TEXT("Set Default Input Component Class to EnhancedInputComponent")); return; }
    auto On = [&](const TCHAR* N, ETriggerEvent T, void (ASoldierCharacter::*F)()) { E->BindAction(Actions[N], T, this, F); };
    E->BindAction(Actions["Move"], ETriggerEvent::Triggered, this, &ASoldierCharacter::DoMove);
    E->BindAction(Actions["Move"], ETriggerEvent::Completed, this, &ASoldierCharacter::StopMove);
    E->BindAction(Actions["Look"], ETriggerEvent::Triggered, this, &ASoldierCharacter::DoLook);
    On(TEXT("Jump"), ETriggerEvent::Started, &ASoldierCharacter::DoJump);
    E->BindAction(Actions["Jump"], ETriggerEvent::Completed, this, &ACharacter::StopJumping);
    On(TEXT("Run"), ETriggerEvent::Started, &ASoldierCharacter::RunOn);
    On(TEXT("Run"), ETriggerEvent::Completed, &ASoldierCharacter::RunOff);
    On(TEXT("Fire"), ETriggerEvent::Started, &ASoldierCharacter::FireOn);
    On(TEXT("Fire"), ETriggerEvent::Completed, &ASoldierCharacter::FireOff);
    On(TEXT("Aim"), ETriggerEvent::Started, &ASoldierCharacter::AimOn);
    On(TEXT("Aim"), ETriggerEvent::Completed, &ASoldierCharacter::AimOff);
    On(TEXT("Reload"), ETriggerEvent::Started, &ASoldierCharacter::Reload);
    On(TEXT("Next"), ETriggerEvent::Started, &ASoldierCharacter::NextWeapon);
    On(TEXT("Slot1"), ETriggerEvent::Started, &ASoldierCharacter::SelectRifle);
    On(TEXT("Slot2"), ETriggerEvent::Started, &ASoldierCharacter::SelectPistol);
    On(TEXT("Slot3"), ETriggerEvent::Started, &ASoldierCharacter::SelectShotgun);
    On(TEXT("Roll"), ETriggerEvent::Started, &ASoldierCharacter::Roll);
    On(TEXT("Slide"), ETriggerEvent::Started, &ASoldierCharacter::SlideOrCrouch);
}

void ASoldierCharacter::DoMove(const FInputActionValue& V)
{
    MoveInput = V.Get<FVector2D>();
    if (Move != EMove::Normal) return;
    const FRotator Yaw(0, GetControlRotation().Yaw, 0);
    AddMovementInput(Yaw.Vector(), MoveInput.Y);
    AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), MoveInput.X);
}
void ASoldierCharacter::StopMove(const FInputActionValue&) { MoveInput = FVector2D::ZeroVector; }
void ASoldierCharacter::DoLook(const FInputActionValue& V)
{
    const FVector2D L = V.Get<FVector2D>();
    AddControllerYawInput(L.X);
    AddControllerPitchInput(-L.Y);
}
void ASoldierCharacter::RunOn()  { GetCharacterMovement()->MaxWalkSpeed = RunSpeed; }
void ASoldierCharacter::RunOff() { GetCharacterMovement()->MaxWalkSpeed = WalkSpeed; }
void ASoldierCharacter::FireOn()  { if (Move != EMove::Dead) { bFiring = bShotPending = true; } }
void ASoldierCharacter::FireOff() { bFiring = false; }
void ASoldierCharacter::AimOn()   { if (Move != EMove::Dead) { bAiming = true; } }
void ASoldierCharacter::AimOff()  { bAiming = false; }

void ASoldierCharacter::SelectWeapon(int32 Index)
{
    if (Move == EMove::Dead || !States.IsValidIndex(Index) || Index == Current) return;
    States[Current].CancelReload();
    Current = Index;
    bFiring = bShotPending = false;
    EquipVisual();
}

void ASoldierCharacter::Reload()
{
    if (Move != EMove::Dead && States.IsValidIndex(Current) && States[Current].StartReload() && ReloadMontage)
        PlayAnimMontage(ReloadMontage);
}

void ASoldierCharacter::NextWeapon()
{
    if (Move == EMove::Dead || States.Num() == 0) return;
    States[Current].CancelReload();
    Current = (Current + 1) % States.Num();
    bFiring = bShotPending = false;
    EquipVisual();
}

void ASoldierCharacter::EquipVisual()
{
    if (!Weapons.IsValidIndex(Current)) return;
    UStaticMesh* WeaponMesh = Weapons[Current].Mesh;
    Gun->SetStaticMesh(WeaponMesh ? WeaponMesh : PlaceholderGun.Get());
    // Same recipe as the companions (URCWeaponComponent::AttachRifleToBody):
    // ik_hand_gun weapon socket, normalize to ~70 cm, long axis -> socket +X,
    // muzzle at the -end so flip 180 to point it away.
    FName Socket = TEXT("ik_hand_gun");
    if (!GetMesh()->DoesSocketExist(Socket))
    {
        Socket = HandBone.IsNone() ? FName(TEXT("hand_r")) : HandBone;
    }
    Gun->AttachToComponent(GetMesh(), FAttachmentTransformRules(
        EAttachmentRule::KeepRelative, true), Socket);
    if (WeaponMesh)
    {
        const FBoxSphereBounds B = WeaponMesh->GetBounds();
        const FVector Ext = B.BoxExtent * 2.0f;
        const float Longest = FMath::Max3(Ext.X, Ext.Y, Ext.Z);
        if (Longest > KINDA_SMALL_NUMBER)
        {
            const float S = 70.0f / Longest;
            Gun->SetRelativeScale3D(FVector(S));
            FRotator Align = FRotator::ZeroRotator;
            if (Longest == Ext.Y) { Align.Yaw = -90.0f; }
            else if (Longest == Ext.Z) { Align.Pitch = 90.0f; }
            Align.Yaw += 180.0f;
            Gun->SetRelativeRotation(Align);
            Gun->SetRelativeLocation(FVector(8.0f, 0.0f, -4.0f) - Align.RotateVector(B.Origin * S));
        }
    }
    else
    {
        const float Length = Current == 1 ? 0.25f : 0.7f;
        Gun->SetRelativeScale3D(FVector(Length, 0.06f, 0.1f));
        Gun->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
    }
}

void ASoldierCharacter::PoseGunOnHands()
{
    if (!Gun || !GetMesh() || !Weapons.IsValidIndex(Current)) return;
    UStaticMesh* WeaponMesh = Weapons[Current].Mesh;
    if (!WeaponMesh || Gun->GetStaticMesh() != WeaponMesh) return;

    FRotator Align = FRotator::ZeroRotator;
    FVector ScaledOrigin = FVector::ZeroVector;
    float S = 1.0f;
    const FBoxSphereBounds B = WeaponMesh->GetBounds();
    const FVector Ext = B.BoxExtent * 2.0f;
    const float Longest = FMath::Max3(Ext.X, Ext.Y, Ext.Z);
    if (Longest == Ext.Y) { Align.Yaw = -90.0f; }
    else if (Longest == Ext.Z) { Align.Pitch = 90.0f; }
    Align.Yaw += 180.0f;
    if (Longest > KINDA_SMALL_NUMBER)
    {
        S = 70.0f / Longest;
        ScaledOrigin = B.Origin * S;
    }

    const FVector Fwd = GetActorForwardVector();
    const FVector Up = GetActorUpVector();
    const FQuat GunQ = FRotationMatrix::MakeFromXZ(Fwd, Up).ToQuat();
    const FName GripBone = HandBone.IsNone() ? FName(TEXT("hand_r")) : HandBone;
    const FVector RHand = GetMesh()->GetSocketLocation(GripBone);
    const FQuat WorldQ = GunQ * FQuat(Align);
    const FVector Pos = RHand + Fwd * 15.0f - Up * 5.0f
        - WorldQ.RotateVector(ScaledOrigin);
    Gun->SetWorldLocationAndRotation(Pos, WorldQ);
    Gun->SetWorldScale3D(FVector(S));
}

void ASoldierCharacter::Shoot()
{
    if (!Controller) return;
    const FSoldierWeapon& W = Weapons[Current];
    FVector Eye; FRotator Aim;
    Controller->GetPlayerViewPoint(Eye, Aim);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(SoldierShot), true, this);
    const float Spread = bAiming ? W.SpreadDeg * 0.45f : W.SpreadDeg;
    for (int32 i = 0; i < W.Pellets; ++i)
    {
        const FVector Dir = FMath::VRandCone(Aim.Vector(), FMath::DegreesToRadians(Spread));
        const FVector End = Eye + Dir * 10000.f;
        FHitResult Hit;
        const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Params);
        DrawDebugLine(GetWorld(), Gun->GetComponentLocation(), bHit ? Hit.ImpactPoint : End, FColor::Yellow, false, 0.08f);
        if (bHit && Hit.GetActor())
        {
            const bool bHead = Hit.BoneName.ToString().Contains(TEXT("head"), ESearchCase::IgnoreCase);
            const float Dmg = bHead ? W.Damage * 2.0f : W.Damage;
            UGameplayStatics::ApplyPointDamage(Hit.GetActor(), Dmg, Dir, Hit, Controller, this, nullptr);
            HitmarkerTimer = 0.16f;
        }
    }
    AddControllerPitchInput(-0.15f);
    if (FireMontage) PlayAnimMontage(FireMontage);
}

void ASoldierCharacter::DoJump()
{
    if (Move == EMove::Dead || Move == EMove::Mantle || Move == EMove::Roll) return;
    if (Move == EMove::Slide) EndSlide();
    if (IsCrouched()) { UnCrouch(); return; }
    if (TryMantle() || TryWallJump()) return;
    Jump();
}

void ASoldierCharacter::OnJumped_Implementation()
{
    Super::OnJumped_Implementation();
    if (JumpCurrentCount >= 2)
        StartSpin(MoveInput.Y < -0.1f ? FVector(0, -1, 0) : FVector(0, 1, 0), 0.6f, FlipMontage);
}

void ASoldierCharacter::Landed(const FHitResult& Hit)
{
    Super::Landed(Hit);
    if (SpinDuration > 0.f && Move == EMove::Normal) SpinTime = SpinDuration; // finish the flip upright
}

bool ASoldierCharacter::TryWallJump()
{
    if (!GetCharacterMovement()->IsFalling()) return false;
    const FVector Start = GetActorLocation();
    FCollisionQueryParams Params(NAME_None, false, this);
    for (const FVector& Dir : { GetActorForwardVector(), GetActorRightVector(), -GetActorRightVector() })
    {
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Dir * 75.f, ECC_Visibility, Params)
            && FMath::Abs(Hit.ImpactNormal.Z) < 0.2f)
        {
            LaunchCharacter(Hit.ImpactNormal * 550.f + FVector(0, 0, 600.f), true, true);
            return true;
        }
    }
    return false;
}

bool ASoldierCharacter::TryMantle()
{
    UWorld* World = GetWorld();
    const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
    const FVector Loc = GetActorLocation(), Fwd = GetActorForwardVector();
    const float Feet = Loc.Z - Half;
    FCollisionQueryParams Params(NAME_None, false, this);

    FHitResult Wall, Top;
    const FVector Knee(Loc.X, Loc.Y, Feet + 50.f);
    if (!World->LineTraceSingleByChannel(Wall, Knee, Knee + Fwd * (Radius + 50.f), ECC_Visibility, Params)) return false;
    const FVector Over = Wall.ImpactPoint + Fwd * (Radius + 5.f);
    if (!World->LineTraceSingleByChannel(Top, FVector(Over.X, Over.Y, Feet + 200.f), FVector(Over.X, Over.Y, Feet + 50.f), ECC_Visibility, Params))
        return false;
    if (Top.bStartPenetrating || Top.ImpactNormal.Z < 0.7f) return false;

    const FVector Target = Top.ImpactPoint + FVector(0, 0, Half + 2.f);
    if (World->OverlapBlockingTestByChannel(Target, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, Half), Params))
        return false;

    Move = EMove::Mantle; MoveTime = 0.f;
    MantleFrom = Loc; MantleTo = Target;
    GetCharacterMovement()->StopMovementImmediately();
    GetCharacterMovement()->SetMovementMode(MOVE_Flying);
    return true;
}

void ASoldierCharacter::Roll()
{
    if (Move != EMove::Normal || IsCrouched() || !GetCharacterMovement()->IsMovingOnGround()) return;
    const FVector2D In = MoveInput.IsNearlyZero() ? FVector2D(0, 1) : MoveInput.GetSafeNormal();
    const FRotationMatrix Yaw(FRotator(0, GetControlRotation().Yaw, 0));
    RollDir = Yaw.GetUnitAxis(EAxis::X) * In.Y + Yaw.GetUnitAxis(EAxis::Y) * In.X;
    Move = EMove::Roll; MoveTime = 0.f;
    // Axis in capsule space: pitch for forward/back, roll for sideways.
    StartSpin(FVector(-In.X, In.Y, 0), 0.6f, RollMontage);
}

void ASoldierCharacter::SlideOrCrouch()
{
    UCharacterMovementComponent* M = GetCharacterMovement();
    if (Move == EMove::Slide) { EndSlide(); return; }
    if (Move != EMove::Normal) return;
    if (IsCrouched()) { UnCrouch(); return; }
    const bool bSlide = M->IsMovingOnGround() && GetVelocity().Size2D() > WalkSpeed + 50.f;
    Crouch();
    if (!bSlide) return;
    Move = EMove::Slide; MoveTime = 0.f;
    M->MaxWalkSpeedCrouched = 1000.f;
    M->GroundFriction = 0.2f;
    M->BrakingDecelerationWalking = 400.f;
    M->Velocity = GetVelocity().GetSafeNormal2D() * 1000.f;
}

void ASoldierCharacter::EndSlide()
{
    UCharacterMovementComponent* M = GetCharacterMovement();
    const UCharacterMovementComponent* Def = GetDefault<ACharacter>(GetClass())->GetCharacterMovement();
    M->MaxWalkSpeedCrouched = Def->MaxWalkSpeedCrouched;
    M->GroundFriction = Def->GroundFriction;
    M->BrakingDecelerationWalking = Def->BrakingDecelerationWalking;
    UnCrouch();
    Move = EMove::Normal;
}

void ASoldierCharacter::StartSpin(const FVector& LocalAxis, float Duration, UAnimMontage* Montage)
{
    if (Montage) { PlayAnimMontage(Montage); return; }
    SpinAxis = LocalAxis.GetSafeNormal();
    SpinTime = 0.f; SpinDuration = Duration;
}

void ASoldierCharacter::UpdateSpin(float Dt)
{
    if (SpinDuration <= 0.f) return;
    SpinTime = FMath::Min(SpinTime + Dt, SpinDuration);
    const float Angle = 2.f * PI * SpinTime / SpinDuration;
    const FQuat Spin(SpinAxis, SpinTime >= SpinDuration ? 0.f : Angle);
    // Rotate around the capsule centre, not the feet.
    GetMesh()->SetRelativeLocationAndRotation(
        Spin.RotateVector(GetBaseTranslationOffset()), Spin * GetBaseRotationOffset());
    if (SpinTime >= SpinDuration) SpinDuration = 0.f;
}

void ASoldierCharacter::Tick(float Dt)
{
    Super::Tick(Dt);
    if (Move == EMove::Dead || !States.IsValidIndex(Current)) return;
    UCharacterMovementComponent* M = GetCharacterMovement();
    MoveTime += Dt;

    if (Move == EMove::Roll)
    {
        M->Velocity.X = RollDir.X * 800.f;
        M->Velocity.Y = RollDir.Y * 800.f;
        if (MoveTime >= 0.6f) Move = EMove::Normal;
    }
    else if (Move == EMove::Slide)
    {
        if (MoveTime > 1.f || M->IsFalling() || GetVelocity().Size2D() < 250.f) EndSlide();
    }
    else if (Move == EMove::Mantle)
    {
        const float A = FMath::Min(MoveTime / 0.4f, 1.f);
        FVector P = FMath::Lerp(MantleFrom, MantleTo, A);
        P.Z = FMath::Lerp(MantleFrom.Z, MantleTo.Z, FMath::Min(A * 1.6f, 1.f)); // up first, then over
        SetActorLocation(P);
        if (A >= 1.f) { M->SetMovementMode(MOVE_Walking); Move = EMove::Normal; }
    }
    UpdateSpin(Dt);

    if (GetMesh() && RifleIdleAnim)
    {
        UAnimationAsset* Want = (GetVelocity().Size2D() > 20.0f && RifleJogAnim) ? RifleJogAnim : RifleIdleAnim;
        if (Want != CurrentRifleAnim)
        {
            GetMesh()->PlayAnimation(Want, true);
            CurrentRifleAnim = Want;
        }
    }
    PoseGunOnHands();

    HitmarkerTimer = FMath::Max(0.f, HitmarkerTimer - Dt);
    if (Boom && Camera)
    {
        Boom->TargetArmLength = FMath::FInterpTo(Boom->TargetArmLength, bAiming ? 185.f : 320.f, Dt, 12.f);
        Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, bAiming ? 65.f : 90.f, Dt, 12.f));
    }

    FWeaponState& S = States[Current];
    S.Tick(Dt);
    const bool bWants = Weapons[Current].bAutomatic ? bFiring : bShotPending;
    if (bWants && Move != EMove::Roll && Move != EMove::Mantle)
    {
        if (S.TryFire()) Shoot();
        else if (S.Mag == 0) Reload();
        bShotPending = false;
    }

    if (GEngine && IsLocallyControlled())
        GEngine->AddOnScreenDebugMessage(1, 0.f, FColor::White, FString::Printf(TEXT("%s  %d / %d%s   HP %.0f"),
            *Weapons[Current].Name, S.Mag, S.Reserve, S.IsReloading() ? TEXT("  reloading") : TEXT(""), Health));
}

float ASoldierCharacter::TakeDamage(float Amount, struct FDamageEvent const& Event, AController* InstigatedBy, AActor* Causer)
{
    if (Move == EMove::Dead || Move == EMove::Roll) return 0.f; // roll gives i-frames
    const float Taken = Super::TakeDamage(Amount, Event, InstigatedBy, Causer);
    Health = FMath::Max(0.f, Health - Taken);
    if (Health <= 0.f)
    {
        Move = EMove::Dead; bFiring = false;
        GetCharacterMovement()->DisableMovement();
        GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
        GetMesh()->SetSimulatePhysics(true); // needs the Physics Asset made at import
    }
    return Taken;
}
