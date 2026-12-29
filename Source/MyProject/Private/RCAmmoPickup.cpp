// Ruined City -- ammo pickup implementation.
#include "RCAmmoPickup.h"

#include "RCPlayerCharacter.h"
#include "URCWeaponComponent.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Engine.h"

ARCAmmoPickup::ARCAmmoPickup()
{
	PrimaryActorTick.bCanEverTick = true;

	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupSphere"));
	RootComponent = Sphere;
	Sphere->InitSphereRadius(90.0f);
	Sphere->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Sphere->SetGenerateOverlapEvents(true);

	OrbMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Orb"));
	OrbMesh->SetupAttachment(Sphere);
	OrbMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OrbMesh->SetCastShadow(false);
	if (UStaticMesh* Mesh = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(),
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"))))
	{
		OrbMesh->SetStaticMesh(Mesh);
	}
	OrbMesh->SetRelativeScale3D(FVector(0.18f));
	OrbMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 24.0f));
	if (UMaterialInterface* Mat = Cast<UMaterialInterface>(StaticLoadObject(
		UMaterialInterface::StaticClass(), nullptr,
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))))
	{
		OrbMesh->SetMaterial(0, Mat);
	}
	if (UMaterialInstanceDynamic* MID = OrbMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		const FLinearColor Ammo(0.25f, 1.0f, 0.55f, 1.0f);
		MID->SetVectorParameterValue(TEXT("Color"), Ammo);
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), Ammo);
		MID->SetScalarParameterValue(TEXT("EmissiveStrength"), 18.0f);
	}

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Sphere);
	Glow->SetLightColor(FLinearColor(0.25f, 1.0f, 0.55f));
	Glow->SetIntensity(900.0f);
	Glow->SetAttenuationRadius(500.0f);
	Glow->SetRelativeLocation(FVector(0.0f, 0.0f, 30.0f));
}

void ARCAmmoPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	BobPhase += DeltaSeconds * 2.6f;
	if (OrbMesh)
	{
		OrbMesh->SetRelativeLocation(FVector(0.0f, 0.0f,
			24.0f + FMath::Sin(BobPhase) * 7.0f));
		OrbMesh->AddLocalRotation(FRotator(0.0f, DeltaSeconds * 140.0f, 0.0f));
	}
	if (Glow)
	{
		Glow->SetIntensity(700.0f + FMath::Sin(BobPhase * 2.0f) * 350.0f);
	}
}

void ARCAmmoPickup::NotifyActorBeginOverlap(AActor* OtherActor)
{
	Super::NotifyActorBeginOverlap(OtherActor);
	if (bCollected)
	{
		return; // one-time: never double-grant
	}
	ARCPlayerCharacter* Player = Cast<ARCPlayerCharacter>(OtherActor);
	if (!Player || !Player->Weapon)
	{
		return;
	}
	bCollected = true;
	Sphere->SetGenerateOverlapEvents(false);
	Sphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Player->Weapon->AddReserveAmmo(RoundsGranted);
	UE_LOG(LogTemp, Log, TEXT("AmmoPickup: +%d rounds collected"), RoundsGranted);
	Destroy();
}
