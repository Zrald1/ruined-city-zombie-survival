// Ruined City -- crane trap implementation (Stage 4, solo-authored).
#include "RCCraneTrap.h"

#include "RC.h"
#include "RCNoiseSubsystem.h"
#include "RCNoiseTypes.h"
#include "RCProceduralAudio.h"
#include "Engine/World.h"

ARCCraneTrap::ARCCraneTrap()
{
	Kind = ERCTrapKind::CraneLoad;
	CauseTag = FName(TEXT("TrapCrane"));
	TriggerRadiusM = 6.0f;
	TelegraphS = 0.6f; // H16: 0.6 s of Shift or bait.
	KillRadiusM = 9.0f; // Broad gather; the lane filter narrows it.
}

float ARCCraneTrap::DistToSegment2D(const FVector& P, const FVector& A, const FVector& B)
{
	const FVector2D PP(P.X, P.Y);
	const FVector2D AA(A.X, A.Y);
	const FVector2D BB(B.X, B.Y);
	const FVector2D AB = BB - AA;
	const float LenSq = AB.SizeSquared();
	if (LenSq <= 0.0f)
	{
		return FVector2D::Distance(PP, AA);
	}
	const float T = FMath::Clamp(FVector2D::DotProduct(PP - AA, AB) / LenSq, 0.0f, 1.0f);
	return FVector2D::Distance(PP, AA + AB * T);
}

void ARCCraneTrap::FireTrap()
{
	const FVector A = GetActorTransform().TransformPosition(SwingLocalA);
	const FVector B = GetActorTransform().TransformPosition(SwingLocalB);
	TArray<AActor*> Victims;
	CollectVictims(Victims);
	int32 Crushed = 0;
	for (AActor* V : Victims)
	{
		if (DistToSegment2D(V->GetActorLocation(), A, B) <= KillHalfWidthCm)
		{
			KillVictim(V);
			++Crushed;
		}
	}
	if (URCNoiseSubsystem* Noise = GetWorld()->GetSubsystem<URCNoiseSubsystem>())
	{
		Noise->EmitNoise(GetActorLocation(), FireNoiseRadiusM, 1.0f, ERCNoiseSource::Trap);
	}
	if (URCProceduralAudio* Audio = GetWorld()->GetSubsystem<URCProceduralAudio>())
	{
		Audio->PlayTrapSound(Kind, GetActorLocation());
	}
	UE_LOG(LogRC, Log, TEXT("Trap %s swung (%d crushed)."), *TrapId.ToString(), Crushed);
}
