// Ruined City -- objective marker implementation (Stage 3, solo-authored).
#include "RCObjectiveMarker.h"

#include "Components/ArrowComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

ARCObjectiveMarker::ARCObjectiveMarker()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	BeaconArrow = CreateDefaultSubobject<UArrowComponent>(TEXT("BeaconArrow"));
	BeaconArrow->SetupAttachment(Root);
	BeaconArrow->SetRelativeLocation(FVector(0.0f, 0.0f, 350.0f));
	BeaconArrow->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f)); // Point down.
	BeaconArrow->ArrowSize = 2.0f;
	BeaconArrow->SetArrowColor(FLinearColor(1.0f, 0.6f, 0.1f));

	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(Root);
	Label->SetRelativeLocation(FVector(0.0f, 0.0f, 450.0f));
	Label->SetWorldSize(60.0f);
	Label->SetTextRenderColor(FColor(255, 200, 120));

	BeaconLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("BeaconLight"));
	BeaconLight->SetupAttachment(Root);
	BeaconLight->SetRelativeLocation(FVector(0.0f, 0.0f, 350.0f));
	BeaconLight->SetLightColor(FLinearColor(1.0f, 0.55f, 0.15f));
	BeaconLight->SetIntensity(500.0f);
	BeaconLight->SetAttenuationRadius(1200.0f);

	SetActorEnableCollision(false);
	bHasTarget = false;
	SetActorHiddenInGame(true);
}

void ARCObjectiveMarker::SetTarget(const FVector& Target, const FString& Title)
{
	TargetLocation = Target;
	TitleText = Title;
	bHasTarget = true;
	SetActorLocation(TargetLocation);
	SetActorHiddenInGame(false);
}

void ARCObjectiveMarker::ClearTarget()
{
	bHasTarget = false;
	SetActorHiddenInGame(true);
}

void ARCObjectiveMarker::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bHasTarget)
	{
		return;
	}
	// Gentle bob on the arrow.
	const float T = GetWorld()->GetTimeSeconds();
	BeaconArrow->SetRelativeLocation(FVector(0.0f, 0.0f, 350.0f + FMath::Sin(T * 2.0f) * 25.0f));

	// Face the player camera and show title + distance.
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (IsValid(Player))
	{
		const FVector ToPlayer = Player->GetActorLocation() - Label->GetComponentLocation();
		if (!ToPlayer.IsNearlyZero())
		{
			Label->SetWorldRotation(ToPlayer.Rotation());
		}
		const int32 DistM = FMath::RoundToInt(FVector::Dist(Player->GetActorLocation(), TargetLocation) / 100.0f);
		Label->SetText(FText::FromString(FString::Printf(TEXT("%s\n%dm"), *TitleText, DistM)));
	}
}
