// Ruined City -- safe zone: zombies can never attack a pawn inside it.
#include "RCSafeZone.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"

static TArray<TWeakObjectPtr<ARCSafeZone>> GSafeZones;

ARCSafeZone::ARCSafeZone()
{
	PrimaryActorTick.bCanEverTick = false;
	Zone = CreateDefaultSubobject<UBoxComponent>(TEXT("Zone"));
	SetRootComponent(Zone);
	Zone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Zone->SetBoxExtent(ZoneExtent);

	Beacon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beacon"));
	Beacon->SetupAttachment(Zone);
	Beacon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beacon->SetCastShadow(false);

	BeaconLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BeaconLight"));
	BeaconLight->SetupAttachment(Zone);
	BeaconLight->SetLightColor(FLinearColor(0.15f, 1.0f, 0.45f));
	BeaconLight->SetIntensity(9000.0f);
	BeaconLight->SetAttenuationRadius(4000.0f);
	BeaconLight->SetRelativeLocation(FVector(0.0f, 0.0f, 300.0f));

	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(Zone);
	Label->SetText(FText::FromString(TEXT("SAFE ZONE")));
	Label->SetTextRenderColor(FColor::FromHex(TEXT("3CFF7A")));
	Label->SetWorldSize(60.0f);
	Label->SetHorizontalAlignment(EHorizTextAligment::EHTA_Center);
	Label->SetRelativeLocation(FVector(0.0f, 0.0f, 220.0f));
}

void ARCSafeZone::BeginPlay()
{
	Super::BeginPlay();
	Zone->SetBoxExtent(ZoneExtent);
	if (UStaticMesh* Cyl = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"))))
	{
		Beacon->SetStaticMesh(Cyl);
		Beacon->SetRelativeScale3D(FVector(0.7f, 0.7f, 9.0f));
		Beacon->SetRelativeLocation(FVector(0.0f, 0.0f, 420.0f));
	}
	if (UMaterialInterface* Mat = Cast<UMaterialInterface>(StaticLoadObject(UMaterialInterface::StaticClass(), nullptr,
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))))
	{
		Beacon->SetMaterial(0, Mat);
	}
	if (UMaterialInstanceDynamic* MID = Beacon->CreateAndSetMaterialInstanceDynamic(0))
	{
		const FLinearColor Safe(0.1f, 1.0f, 0.4f, 1.0f);
		MID->SetVectorParameterValue(TEXT("Color"), Safe);
		MID->SetVectorParameterValue(TEXT("EmissiveColor"), Safe);
		MID->SetScalarParameterValue(TEXT("EmissiveStrength"), 18.0f);
	}
	GSafeZones.Add(this);
}

void ARCSafeZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GSafeZones.Remove(this);
	Super::EndPlay(EndPlayReason);
}

bool ARCSafeZone::IsSafeFromZombies(const AActor* Actor)
{
	if (!Actor)
	{
		return false;
	}
	const FVector P = Actor->GetActorLocation();
	for (const TWeakObjectPtr<ARCSafeZone>& Weak : GSafeZones)
	{
		const ARCSafeZone* Zone = Weak.Get();
		if (!Zone || !Zone->Zone)
		{
			continue;
		}
		const FVector Rel = Zone->Zone->GetComponentTransform().InverseTransformPosition(P);
		const FVector E = Zone->Zone->GetUnscaledBoxExtent();
		if (FMath::Abs(Rel.X) <= E.X && FMath::Abs(Rel.Y) <= E.Y && FMath::Abs(Rel.Z) <= E.Z)
		{
			return true;
		}
	}
	return false;
}
