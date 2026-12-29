// Ruined City -- grenade pickup implementation.
#include "RCGrenadePickup.h"

#include "RC.h"
#include "RCPlayerCharacter.h"
#include "URCWeaponComponent.h"

#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

ARCGrenadePickup::ARCGrenadePickup()
{
	PrimaryActorTick.bCanEverTick = true;

	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupSphere"));
	RootComponent = Sphere;
	Sphere->InitSphereRadius(90.0f);
	Sphere->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Sphere->SetGenerateOverlapEvents(true);

	// Kept as an orb on purpose (not the grenade weapon mesh): the pickup reads
	// as a reward glow, and the grenade mesh belongs to the weapon component.
	OrbMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Orb"));
	OrbMesh->SetupAttachment(Sphere);
	OrbMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OrbMesh->SetCastShadow(false);
	if (UStaticMesh* Mesh = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(),
		nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"))))
	{
		OrbMesh->SetStaticMesh(Mesh);
	}
	// Slightly larger than the ammo orb so the silhouette also differs.
	OrbMesh->SetRelativeScale3D(FVector(0.22f));
	OrbMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 24.0f));
	if (UMaterialInterface* Mat = Cast<UMaterialInterface>(StaticLoadObject(
		UMaterialInterface::StaticClass(), nullptr,
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))))
	{
		OrbMesh->SetMaterial(0, Mat);
	}
	if (UMaterialInstanceDynamic* MID = OrbMesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		// Warm orange/red vs the ammo pickup's green (0.25, 1.0, 0.55).
		const FLinearColor Grenade(1.0f, 0.32f, 0.06f, 1.0f);
		MID->SetVectorParameterValue(TEXT("Color"), Grenade);
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), Grenade);
		MID->SetScalarParameterValue(TEXT("EmissiveStrength"), 22.0f);
	}

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Sphere);
	Glow->SetLightColor(FLinearColor(1.0f, 0.32f, 0.06f));
	Glow->SetIntensity(1100.0f);
	Glow->SetAttenuationRadius(500.0f);
	Glow->SetRelativeLocation(FVector(0.0f, 0.0f, 30.0f));
}

void ARCGrenadePickup::Tick(float DeltaSeconds)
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
		Glow->SetIntensity(850.0f + FMath::Sin(BobPhase * 2.0f) * 400.0f);
	}
}

void ARCGrenadePickup::NotifyActorBeginOverlap(AActor* OtherActor)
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
	// Weapon component contract: public void AddGrenades(int32 Count).
	Player->Weapon->AddGrenades(GrenadesGranted);
	Sphere->SetGenerateOverlapEvents(false);
	Sphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UE_LOG(LogRC, Display, TEXT("GrenadePickup: +%d grenade collected"), GrenadesGranted);
	Destroy();
}
