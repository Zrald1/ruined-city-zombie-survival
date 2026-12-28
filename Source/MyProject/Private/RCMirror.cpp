// Ruined City — RCMirror.cpp

#include "RCMirror.h"

#include "Components/PlanarReflectionComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RC.h"
#include "UObject/ConstructorHelpers.h"

ARCMirror::ARCMirror()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(
		TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Cube = CubeAsset.Succeeded() ? CubeAsset.Object : nullptr;

	// Mirror faces local +X. The actor is spawned yaw+180 relative to the
	// player, so +X points back toward them.
	Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frame"));
	Frame->SetupAttachment(Root);
	if (Cube)
	{
		Frame->SetStaticMesh(Cube);
	}
	Frame->SetRelativeLocation(FVector(0.0f, 0.0f, 110.0f));
	Frame->SetRelativeScale3D(FVector(0.08f, 1.9f, 2.2f)); // 8 deep, 190 wide, 220 tall (cm)
	Frame->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);

	Glass = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Glass"));
	Glass->SetupAttachment(Root);
	if (Cube)
	{
		Glass->SetStaticMesh(Cube);
	}
	Glass->SetRelativeLocation(FVector(4.5f, 0.0f, 110.0f));
	Glass->SetRelativeScale3D(FVector(0.015f, 1.8f, 2.1f));
	Glass->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);

	// Plane normal = local +Z; pitch -90 maps it onto actor +X (toward player).
	Reflection = CreateDefaultSubobject<UPlanarReflectionComponent>(TEXT("Reflection"));
	Reflection->SetupAttachment(Root);
	Reflection->SetRelativeLocationAndRotation(
		FVector(6.0f, 0.0f, 110.0f), FRotator(-90.0f, 0.0f, 0.0f));
	Reflection->PrefilterRoughness = 0.05f;
	Reflection->DistanceFromPlaneFadeoutStart = 400.0f;
	Reflection->DistanceFromPlaneFadeoutEnd = 900.0f;

	// Frame: flat dark emissive (no checker). Glass MUST be a lit material —
	// unlit surfaces never sample the planar reflection, which is why the
	// mirror face rendered pure black.
	UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Engine/ArtTools/RenderToTexture/Materials/Debug/M_Emissive_Color.M_Emissive_Color"));
	if (Flat)
	{
		Frame->SetMaterial(0, Flat);
		if (UMaterialInstanceDynamic* FrameMID =
				Frame->CreateAndSetMaterialInstanceDynamic(0))
		{
			FrameMID->SetVectorParameterValue(
				TEXT("Color"), FLinearColor(0.05f, 0.05f, 0.06f));
			FrameMID->SetVectorParameterValue(
				TEXT("EmissiveColor"), FLinearColor(0.05f, 0.05f, 0.06f));
		}
	}
	if (UMaterialInterface* Lit = UMaterial::GetDefaultMaterial(MD_Surface))
	{
		Glass->SetMaterial(0, Lit);
	}

	UE_LOG(LogRC, Log, TEXT("RCMirror: spawned, planar reflection facing +X"));
}
