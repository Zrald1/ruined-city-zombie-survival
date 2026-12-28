#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TP_FirstPersonCharacter.generated.h"

class UCameraComponent;
class USkeletalMeshComponent;

UCLASS()
class TP_FIRSTPERSON_API ATP_FirstPersonCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> FirstPersonMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCameraComponent> FirstPersonCameraComponent = nullptr;
};
