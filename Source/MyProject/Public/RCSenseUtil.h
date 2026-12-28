// Ruined City -- shared zombie sense helpers (Stage 2, senses-sync owner).
// Frozen masters obeyed:
//   stages/stage-1.md -- URCNoiseSubsystem.EmitNoise takes meters; FRCNoiseEvent
//     .Radius is the EFFECTIVE radius in meters (cover + intensity already
//     applied); ARCCoverZone overlap + crouch = HIDDEN; all numbers come from
//     URCBalanceData (Balance.csv) with compiled fallbacks.
//   stages/stage-2.md -- sight 18 m / 70 deg full cone, cover 5.5 m via
//     ARCCoverZone::GetSightRangeCm; hearing via URCNoiseSubsystem +
//     ReportNoiseEvent feed; alert spreads within the noise ring; Return 8 s;
//     zombie deaths to S4 traps via TakeDamage (no special case).
//   PRD.md -- zombie wander 1.1 / investigate 2.2 / chase 3.1 m/s, attack <1.8 m,
//     25 dmg, 1.2 s cd; noise radii crouch 3 / walk 10 / sprint 28 / pistol 90 /
//     glass 110 / tripwire blast 100 / vault alarm 38 / siren 65 m.
//
// TUNING TABLE -- every sense number maps to its Balance.csv key
// (URCBalanceData property; CSV key == property name):
//   Sight open range 18 m ............ ZombieSightRange (x100 -> 1800 cm)
//   Sight covered range 5.5 m ........ ZombieSightCovered (x100 -> 550 cm)
//   Sight half-angle 35 deg .......... ZombieSightHalfAngle (full cone 70 deg)
//   Return-to-post delay 8 s ......... ZombieReturnTime
//   Noise radii (meters) ............. NoiseCrouch / NoiseWalk / NoiseSprint /
//     NoisePistol / NoiseGlass / NoiseTripwireBlast / NoiseVaultAlarm /
//     NoiseSiren (hearing helpers consume FRCNoiseEvent.Radius, which the
//     subsystem already scaled from these keys; emitters read the keys)
//   Cover noise multiplier x0.25 ..... CoverNoiseMultiplier
//   Trap lethal damage 999 ........... TrapDamage (kill-credit check only;
//     the TakeDamage path itself takes ALL damage with no trap branch)
//   Line-of-sight trace .............. no key (pure ECC_Visibility geometry)
//   Anti-stuck thresholds ............ local UPROPERTYs on
//     URCAntiStuckComponent (the S1 frozen Balance set has no stuck keys)
//
// TRAP VULNERABILITY (stage-2 frozen): zombies take S4 trap damage through the
// normal AActor::TakeDamage path with NO special case -- no resistance, no
// damage-type branch, no immunity window. IsTrapDamageLethal exists only so
// HUD kill-credit and the end screen can tell trap kills apart.
//
// Balance-null policy: every Balance param may be null. When null (and World
// is available) the helper resolves URCBalanceData::Get(World); with no World
// it uses the compiled S1 defaults listed above, so BT services and unit
// probes never crash on a missing subsystem.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RCNoiseTypes.h"
#include "URCBalanceData.h"
#include "RCSenseUtil.generated.h"

class AActor;

UCLASS()
class MYPROJECT_API URCSenseUtil : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// ---- Cover-aware sight range (wraps ARCCoverZone::GetSightRangeCm) ----

	/** Sight range in cm vs Target: covered 550 when HIDDEN, else open 1800. */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static float GetSightRangeCm(UWorld* World, AActor* Target, URCBalanceData* Balance);

	/** Same range in meters (design space). */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static float GetSightRangeM(UWorld* World, AActor* Target, URCBalanceData* Balance);

	/** Sight half-angle in degrees (35 = 70 deg full cone). */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static float GetSightHalfAngleDeg(URCBalanceData* Balance);

	/** True when any cover zone hides Target (overlap + crouch). */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static bool IsTargetHiddenInCover(UWorld* World, AActor* Target);

	// ---- Hearing range (from noise event + cover) ----

	/**
	 * Effective hearing range in meters for a broadcast event. The subsystem
	 * already applied cover x0.25 and intensity, so this is Event.Radius
	 * clamped at zero -- rings, minimap, and AI all agree by construction.
	 */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static float GetHearingRangeM(const FRCNoiseEvent& Event);

	/**
	 * Pure-math version of the subsystem formula for emitters and probes:
	 * Max(0, Base) x Clamp01(Intensity) x (Hidden ? CoverMult : 1).
	 * Matches URCNoiseSubsystem::EmitNoiseFromInstigator (commutative).
	 */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static float CalcHearingRangeM(float BaseRadiusM, float Intensity01, bool bInstigatorHidden, float CoverMultiplier);

	/** CalcHearingRangeM with the multiplier read from Balance (0.25 fallback). */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static float CalcHearingRangeMWithBalance(float BaseRadiusM, float Intensity01, bool bInstigatorHidden, URCBalanceData* Balance);

	/** True when ListenerLocation sits inside the event ring (meters x100). */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static bool CanHearNoise(const FVector& ListenerLocation, const FRCNoiseEvent& Event);

	/**
	 * Alert-spread predicate: same ring test as CanHearNoise, named for the
	 * spread site. The brain/spawner evaluates this per horde-mate; mates
	 * inside the ring get an investigation point at Event.Origin.
	 */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static bool ShouldSpreadAlertTo(const FVector& ListenerLocation, const FRCNoiseEvent& Event);

	// ---- Line of sight + sight cone + one-stop visibility ----

	/**
	 * Raw visibility ray on ECC_Visibility. Returns true when nothing BLOCKS
	 * the segment (overlaps do not block sight). Ignores IgnoreA/IgnoreB.
	 */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static bool HasLineOfSightRay(UWorld* World, FVector Start, FVector End, AActor* IgnoreA, AActor* IgnoreB);

	/**
	 * Eye-to-chest LOS: viewer eye (APawn view location, else location +150z)
	 * to target actor location (capsule center ~= chest for characters).
	 */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static bool HasLineOfSightToActor(UWorld* World, AActor* Viewer, AActor* Target);

	/**
	 * Horizontal-agnostic cone test: angle between ViewerForward and the
	 * viewer-to-target direction within HalfAngleDeg. Zero distance passes.
	 */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static bool IsInSightCone(FVector ViewerLocation, FVector ViewerForward, FVector TargetLocation, float HalfAngleDeg);

	/**
	 * One-stop BT sight check: cover-aware range AND cone (actor forward is
	 * the S2 view-direction approximation) AND LOS ray. All must pass.
	 */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static bool CanSeeTarget(UWorld* World, AActor* Viewer, AActor* Target, URCBalanceData* Balance);

	// ---- Alert decay / return-to-post bookkeeping ----
	// The brain owns the timestamps (init to -1000.0f = "never stimulated",
	// same convention as the noise subsystem); these helpers compute from them.

	/** Return-to-post delay in seconds (ZombieReturnTime, 8.0 fallback). */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static float GetReturnTimeS(URCBalanceData* Balance);

	/** Seconds since LastStimulusTime, clamped at zero. */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static float LastStimulusAgeS(float WorldTimeNow, float LastStimulusTime);

	/**
	 * Alert 1.0 at the stimulus, linear decay to 0.0 at ReturnTime, 0 after.
	 * Drives investigate urgency and HUD/debug readouts.
	 */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static float AlertLevel01(float WorldTimeNow, float LastStimulusTime, URCBalanceData* Balance);

	/** True once the zombie has been stimulus-free for ReturnTime (PRD 8 s). */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static bool ShouldReturnHome(float WorldTimeNow, float LastStimulusTime, URCBalanceData* Balance);

	/** Seconds left before ShouldReturnHome flips (0 once it has). */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static float TimeUntilReturnS(float WorldTimeNow, float LastStimulusTime, URCBalanceData* Balance);

	// ---- Trap vulnerability (kill-credit only; TakeDamage takes all) ----

	/** True when DamageAmount reaches the lethal trap threshold (999). */
	UFUNCTION(BlueprintPure, Category = "RC|Senses")
	static bool IsTrapDamageLethal(float DamageAmount, URCBalanceData* Balance);
};
