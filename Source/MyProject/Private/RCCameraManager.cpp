// Ruined City -- Stage 1 feel. See RCCameraManager.h.
#include "RCCameraManager.h"

ARCCameraManager::ARCCameraManager()
{
	DefaultFOV = 90.0f;
	ViewPitchMin = -89.0f;
	ViewPitchMax = 89.0f;
}

void ARCCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	Super::UpdateViewTarget(OutVT, DeltaTime);

	// Decay state first so a zero-DeltaTime call cannot re-apply stale shake at full strength.
	Trauma = FMath::Max(0.0f, Trauma - TraumaDecayPerSecond * DeltaTime);
	PunchPitchOffset = FMath::FInterpTo(PunchPitchOffset, 0.0f, DeltaTime, PunchRecoveryPerSecond);

	const float TargetFOVOffset = (bSprintFOVEnabled && bSprinting) ? SprintFOVBoost : 0.0f;
	CurrentFOVOffset = FMath::FInterpTo(CurrentFOVOffset, TargetFOVOffset, DeltaTime, SprintFOVInterpSpeed);
	ShakeTime += DeltaTime * ShakeFrequency;
	ApplyProceduralShake(OutVT.POV);

	OutVT.POV.FOV += CurrentFOVOffset;
	OutVT.POV.Rotation.Pitch += PunchPitchOffset;
}

void ARCCameraManager::AddTrauma(float Amount)
{
	Trauma = FMath::Clamp(Trauma + Amount, 0.0f, 1.0f);
}

void ARCCameraManager::AddPunch(float StrengthDegrees)
{
	PunchPitchOffset = FMath::Clamp(PunchPitchOffset + StrengthDegrees, -MaxPunchDegrees, MaxPunchDegrees);
}

void ARCCameraManager::SetSprinting(bool bNewSprinting)
{
	bSprinting = bNewSprinting;
}

void ARCCameraManager::ApplyProceduralShake(FMinimalViewInfo& POV) const
{
	if (Trauma <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	// Trauma^2 response: small hits whisper, max trauma slams. Layered irrational-frequency
	// sines keep the motion smooth and non-repeating without any asset or noise-table dependency.
	const float Shudder = Trauma * Trauma;
	// ShakeTime advances in UpdateViewTarget (real seconds x frequency).
	const float T = ShakeTime;

	const float PitchNoise = 0.6f * FMath::Sin(T * 1.13f) + 0.4f * FMath::Sin(T * 2.71f + 1.7f);
	const float YawNoise = 0.6f * FMath::Sin(T * 0.97f + 4.2f) + 0.4f * FMath::Sin(T * 2.31f + 0.6f);
	const float RollNoise = 0.6f * FMath::Sin(T * 1.41f + 2.3f) + 0.4f * FMath::Sin(T * 3.17f + 5.1f);
	const float HeaveNoise = 0.6f * FMath::Sin(T * 1.71f + 0.9f) + 0.4f * FMath::Sin(T * 2.93f + 3.4f);
	const float SwayNoise = 0.6f * FMath::Sin(T * 1.29f + 3.0f) + 0.4f * FMath::Sin(T * 2.53f + 1.2f);

	POV.Rotation.Pitch += MaxRotationShakeDegrees * Shudder * PitchNoise;
	POV.Rotation.Yaw += MaxRotationShakeDegrees * Shudder * YawNoise;
	POV.Rotation.Roll += MaxRollShakeDegrees * Shudder * RollNoise;

	const FRotationMatrix ViewBasis(POV.Rotation);
	const FVector Right = ViewBasis.GetScaledAxis(EAxis::Y);
	const FVector Up = ViewBasis.GetScaledAxis(EAxis::Z);
	POV.Location += Right * (MaxLocationShakeCM * Shudder * SwayNoise);
	POV.Location += Up * (MaxLocationShakeCM * 0.6f * Shudder * HeaveNoise);
}
