// Ruined City -- safe zone: zombies can never attack a pawn inside it.
#include "RCSafeZone.h"

#include "RC.h" // LogRC
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

static TArray<TWeakObjectPtr<ARCSafeZone>> GSafeZones;

// The beam material is authored by Content/Python/build_safezone_beacon_material.py.
// If it has not been built yet the beacon falls back to a dimmer stock-emissive
// cylinder so the marker is never an opaque green pipe.
static const TCHAR* GBeamMaterialPath = TEXT("/Game/RuinedCity/FX/M_SafeZoneBeam.M_SafeZoneBeam");

// Engine cylinder is 100 uu across / 100 uu tall, pivot at its centre. Scaling
// to ~0.35 XY and 3.0 Z gives a slim ~0.35 m wide, 3 m tall beam.
static const FVector GBeamScale(0.38f, 0.38f, 3.0f);
static const float GBeamCenterZ = 150.0f; // 100 * 3.0 * 0.5 -> base sits on the ground


ARCSafeZone::ARCSafeZone()
{
	// Tick only drives the beam spin + label facing: pure VFX, no gameplay.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Zone = CreateDefaultSubobject<UBoxComponent>(TEXT("Zone"));
	SetRootComponent(Zone);
	Zone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Zone->SetBoxExtent(ZoneExtent);

	Beacon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beacon"));
	Beacon->SetupAttachment(Zone);
	// The beam is pure VFX: no collision, no shadow, no navmesh impact.
	Beacon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beacon->SetCastShadow(false);
	Beacon->SetCanEverAffectNavigation(false);
	Beacon->SetReceivesDecals(false);

	// Soft accent light only -- the beam carries the read, the light just
	// spills a little green onto the ground and nearby walls.
	BeaconLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BeaconLight"));
	BeaconLight->SetupAttachment(Zone);
	BeaconLight->SetLightColor(FLinearColor(0.30f, 1.0f, 0.52f));
	BeaconLight->SetIntensity(1200.0f);
	BeaconLight->SetAttenuationRadius(1300.0f);
	BeaconLight->SetCastShadows(false);
	BeaconLight->SetRelativeLocation(FVector(0.0f, 0.0f, 120.0f));

	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(Zone);
	Label->SetText(FText::FromString(TEXT("SAFE ZONE")));
	Label->SetTextRenderColor(FColor::FromHex(TEXT("3CFF7A")));
	Label->SetWorldSize(48.0f);
	Label->SetHorizontalAlignment(EHorizTextAligment::EHTA_Center);
	Label->SetVerticalAlignment(EVerticalTextAligment::EVRTA_TextCenter);
	Label->SetRelativeLocation(FVector(0.0f, 0.0f, LabelHeight));
	// The label is drawn globally so it reads from any angle instead of
	// projecting onto whatever wall happens to be beside the zone.
	Label->SetCastShadow(false);
}

void ARCSafeZone::BeginPlay()
{
	Super::BeginPlay();
	// Zone trigger volume: unchanged gameplay contract.
	Zone->SetBoxExtent(ZoneExtent);

	Label->SetRelativeLocation(FVector(0.0f, 0.0f, LabelHeight));

	if (UStaticMesh* Cyl = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr,
		TEXT("/Engine/BasicShapes/Cylinder.Cylinder"))))
	{
		Beacon->SetStaticMesh(Cyl);
		Beacon->SetRelativeScale3D(GBeamScale);
		Beacon->SetRelativeLocation(FVector(0.0f, 0.0f, GBeamCenterZ));
	}

	// Preferred: the authored additive beam material (built by the python
	// script). It is unlit/additive/two-sided, so the world shows through.
	UMaterialInterface* BeamMat = Cast<UMaterialInterface>(StaticLoadObject(
		UMaterialInterface::StaticClass(), nullptr, GBeamMaterialPath));

	if (BeamMat != nullptr)
	{
		Beacon->SetMaterial(0, BeamMat);
		UE_LOG(LogRC, Log, TEXT("SafeZone: beam material %s applied."), GBeamMaterialPath);
	}
	else
	{
		// Fallback: stock emissive material tinted green, deliberately dim so
		// it does not read as an opaque pipe. Run build_safezone_beacon_material.py
		// to get the real beam.
		UE_LOG(LogRC, Warning,
			TEXT("SafeZone: %s missing -- using fallback emissive cylinder. Run Content/Python/build_safezone_beacon_material.py."),
			GBeamMaterialPath);
		if (UMaterialInterface* Mat = Cast<UMaterialInterface>(StaticLoadObject(
			UMaterialInterface::StaticClass(), nullptr,
			TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))))
		{
			Beacon->SetMaterial(0, Mat);
			// Keep the fallback subtle: dim green emissive instead of the old
			// 18x blow-out that read as a solid neon pipe.
			if (UMaterialInstanceDynamic* MID = Beacon->CreateAndSetMaterialInstanceDynamic(0))
			{
				const FLinearColor Safe(0.06f, 0.55f, 0.22f, 1.0f);
				MID->SetVectorParameterValue(TEXT("Color"), Safe);
				MID->SetVectorParameterValue(TEXT("EmissiveColor"), Safe);
				MID->SetScalarParameterValue(TEXT("EmissiveStrength"), 3.0f);
			}
		}
	}

	GSafeZones.Add(this);
}

void ARCSafeZone::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GSafeZones.Remove(this);
	Super::EndPlay(EndPlayReason);
}

void ARCSafeZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Slow spin makes the beam feel alive; it is a symmetric cylinder so the
	// only visible effect is the specular/shading drift across the additive
	// gradient, which is exactly the intent.
	if (Beacon != nullptr && !FMath::IsNearlyZero(BeamSpinDegreesPerSec))
	{
		BeamYaw += BeamSpinDegreesPerSec * DeltaSeconds;
		Beacon->SetRelativeRotation(FRotator(0.0f, BeamYaw, 0.0f));
	}

	// Face the label at the local camera so the text stays readable instead of
	// pasting onto the nearest wall.
	if (Label != nullptr)
	{
		bool bFaced = false;
		if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
		{
			if (PC->PlayerCameraManager != nullptr)
			{
				const FVector CamLoc = PC->PlayerCameraManager->GetCameraLocation();
				const FVector ToCam = CamLoc - Label->GetComponentLocation();
				if (!ToCam.IsNearlyZero())
				{
					Label->SetWorldRotation(ToCam.Rotation());
					bFaced = true;
				}
			}
		}
		if (!bFaced)
		{
			// No camera available (dedicated server / early boot): keep the
			// label upright and horizontal.
			Label->SetWorldRotation(FRotator::ZeroRotator);
		}
		// Keep the label pinned at a fixed height above the beacon base.
		const FVector Loc = Zone->GetComponentLocation() + FVector(0.0f, 0.0f, LabelHeight);
		Label->SetWorldLocation(Loc);
	}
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
