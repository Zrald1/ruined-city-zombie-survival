// Ruined City -- balance data + CSV loader implementation.
#include "URCBalanceData.h"
#include "RC.h"

#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RCNoiseSubsystem.h"

URCBalanceData::URCBalanceData()
{
	ResetToDefaults();
}

void URCBalanceData::ResetToDefaults()
{
	WalkSpeed = 4.2f; SprintSpeed = 5.8f; CrouchSpeed = 2.0f; MaxHP = 100;
	StaminaSprintTime = 9.0f; StaminaRegenTime = 5.0f; ExhaustSlowTime = 15.0f;

	NoiseCrouch = 3.0f; NoiseWalk = 10.0f; NoiseSprint = 28.0f;
	NoisePistol = 90.0f; NoiseGlass = 110.0f; NoiseTripwireBlast = 100.0f;
	NoiseVaultAlarm = 38.0f; NoiseSiren = 65.0f;
	LoudThresholdRadius = 28.0f; NoiseMeterDecayTime = 2.0f;

	// Horde chase speeds = SprintSpeed (5.8) x per-kind multiplier:
	// Walker 1.25 -> 7.25, Runner 1.5 -> 8.7, Brute 1.75 -> 10.15, Wolf 2.25 -> 13.05.
	ZombieWanderSpeed = 1.1f; ZombieInvestigateSpeed = 2.2f;
	HordeChaseMultWalker = 1.25f; HordeChaseMultRunner = 1.5f;
	HordeChaseMultBrute = 1.75f; HordeChaseMultWolf = 2.25f;
	ZombieChaseSpeed = 7.25f; ZombieChaseSpeedRunner = 8.7f;
	ZombieChaseSpeedBrute = 10.15f; WolfChaseSpeed = 13.05f;
	ZombieSightRange = 18.0f; ZombieSightHalfAngle = 35.0f; ZombieSightCovered = 5.5f;
	ZombieAttackRange = 1.8f; ZombieAttackDamage = 25.0f;
	ZombieAttackCooldown = 1.2f; ZombieReturnTime = 8.0f;

	CoverNoiseMultiplier = 0.25f;

	TrapDamage = 999.0f;
	CollapseRadius = 3.4f; CollapseDelay = 0.35f;
	GlassRadius = 4.0f; GlassCooldown = 3.5f;
	GasRadius = 6.5f; GasDetonationDelay = 0.1f; GasKillRange = 18.0f;
	CanalRadius = 6.8f; CanalPulseCycle = 2.5f; CanalResidualDps = 40.0f;
	SniperRadius = 8.5f; SniperExposureTime = 1.5f; SniperDecayMultiplier = 1.5f;
	TripwireRadius = 3.0f; TripwirePromptRange = 4.2f; TripwireKillInset = 0.8f;
	CraneRadius = 4.2f; CraneScreechDelay = 0.6f;

	PistolMagSize = 12; MedkitHeal = 50.0f;
	WedgeMinDist = 2.5f; WedgeMaxDist = 5.0f;
	EnforceHordeSpeedFloors();
}

void URCBalanceData::EnforceHordeSpeedFloors()
{
	// Horde contract: per-kind chase speed = SprintSpeed x mult (Walker 1.25,
	// Runner 1.5, Brute 1.75, Wolf 2.25). CSV/data assets can raise a kind's
	// speed but can never undercut its floor. Multipliers are clamped to a sane
	// positive band so a bad CSV cannot collapse the horde to a crawl or make it
	// teleport.
	HordeChaseMultWalker = FMath::Clamp(HordeChaseMultWalker, 0.25f, 8.0f);
	HordeChaseMultRunner = FMath::Clamp(HordeChaseMultRunner, 0.25f, 8.0f);
	HordeChaseMultBrute = FMath::Clamp(HordeChaseMultBrute, 0.25f, 8.0f);
	HordeChaseMultWolf = FMath::Clamp(HordeChaseMultWolf, 0.25f, 8.0f);
	const float Sprint = FMath::Max(0.1f, SprintSpeed);
	auto ClampKind = [Sprint](float& Speed, float Mult, const TCHAR* Name)
	{
		const float Floor = Mult * Sprint;
		if (Speed < Floor)
		{
			UE_LOG(LogRC, Warning, TEXT("URCBalanceData: %s %.2f below horde floor %.2f; clamped."),
				Name, Speed, Floor);
			Speed = Floor;
		}
	};
	ClampKind(ZombieChaseSpeed, HordeChaseMultWalker, TEXT("ZombieChaseSpeed"));
	ClampKind(ZombieChaseSpeedRunner, HordeChaseMultRunner, TEXT("ZombieChaseSpeedRunner"));
	ClampKind(ZombieChaseSpeedBrute, HordeChaseMultBrute, TEXT("ZombieChaseSpeedBrute"));
	ClampKind(WolfChaseSpeed, HordeChaseMultWolf, TEXT("WolfChaseSpeed"));
}

float URCBalanceData::GetKindChaseSpeed(int32 KindIndex) const
{
	// KindIndex mirrors EZombieKind: Runner 0, Walker 1, Brute 2, Wolf 3.
	switch (KindIndex)
	{
	case 0: return ZombieChaseSpeedRunner;
	case 2: return ZombieChaseSpeedBrute;
	case 3: return WolfChaseSpeed;
	case 1:
	default: return ZombieChaseSpeed;
	}
}

FString URCBalanceData::GetDefaultBalancePath()
{
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("RuinedCity/Layout/Balance.csv"));
}

bool URCBalanceData::LoadFromDefaultCSV()
{
	FString Error;
	if (LoadFromCSV(GetDefaultBalancePath(), Error))
	{
		return true;
	}
	// Packaged fallback: CSV shipped next to the exe (pak Content is read-only).
	const FString LoosePath = FPaths::Combine(FPaths::ProjectDir(), TEXT("RuinedCity/Layout/Balance.csv"));
	if (LoadFromCSV(LoosePath, Error))
	{
		return true;
	}
	UE_LOG(LogRC, Warning, TEXT("URCBalanceData: no Balance.csv found (%s); using compiled defaults."), *Error);
	return false;
}

bool URCBalanceData::LoadFromCSV(const FString& AbsolutePath, FString& OutError)
{
	FString Content;
	if (!FFileHelper::LoadFileToString(Content, *AbsolutePath))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *AbsolutePath);
		return false;
	}
	TArray<FString> Lines;
	Content.ParseIntoArrayLines(Lines);
	int32 Applied = 0;
	TArray<FString> Unknown;
	// Reset first so a partial CSV never keeps stale values from a prior load.
	ResetToDefaults();
	for (FString& RawLine : Lines)
	{
		const FString Line = RawLine.TrimStartAndEnd();
		if (Line.IsEmpty() || Line.StartsWith(TEXT("#")))
		{
			continue;
		}
		FString Key, Value;
		if (!Line.Split(TEXT(","), &Key, &Value))
		{
			continue; // not a Key,Value row (e.g. header) -- skip, don't fail
		}
		if (ApplyKeyValue(Key.TrimStartAndEnd(), Value.TrimStartAndEnd()))
		{
			++Applied;
		}
		else
		{
			Unknown.Add(Key.TrimStartAndEnd());
		}
	}
	// Horde speed contract wins over whatever the CSV said.
	EnforceHordeSpeedFloors();
	if (Unknown.Num() > 0)
	{
		OutError = FString::Printf(TEXT("%d rows applied, %d unknown keys: %s"),
			Applied, Unknown.Num(), *FString::Join(Unknown, TEXT(";")));
		UE_LOG(LogRC, Warning, TEXT("URCBalanceData: %s"), *OutError);
	}
	else
	{
		OutError.Empty();
		UE_LOG(LogRC, Log, TEXT("URCBalanceData: applied %d rows from %s"), Applied, *AbsolutePath);
	}
	return true;
}

bool URCBalanceData::WriteDefaultCSV(FString& OutError)
{
	TArray<FString> Lines;
	Lines.Add(TEXT("# Ruined City balance -- Key,Value. Sources: PRD.md + research/html-extract.md."));
	Lines.Add(TEXT("# Units: speeds m/s, radii/distances m, damage HP, times s, multipliers x."));
	// No header row: LoadFromCSV warns on unknown keys, so none is emitted.
	AppendAllRows(Lines);
	const FString Path = GetDefaultBalancePath();
	if (!FFileHelper::SaveStringToFile(FString::Join(Lines, TEXT("\n")) + TEXT("\n"), *Path))
	{
		OutError = FString::Printf(TEXT("cannot write %s"), *Path);
		return false;
	}
	OutError.Empty();
	return true;
}

URCBalanceData* URCBalanceData::Get(const UWorld* World)
{
	if (const UWorld* MutableWorld = const_cast<UWorld*>(World))
	{
		if (URCNoiseSubsystem* Sub = MutableWorld->GetSubsystem<URCNoiseSubsystem>())
		{
			return Sub->GetBalance();
		}
	}
	return const_cast<URCBalanceData*>(GetDefault<URCBalanceData>());
}

bool URCBalanceData::ApplyKeyValue(const FString& Key, const FString& Value)
{
	// Floats parse with Atof; ints with Atoi. One branch per UPROPERTY above.
#define RC_APPLY_FLOAT(Name) if (Key == TEXT(#Name)) { Name = FCString::Atof(*Value); return true; }
#define RC_APPLY_INT(Name) if (Key == TEXT(#Name)) { Name = FCString::Atoi(*Value); return true; }
	RC_APPLY_FLOAT(WalkSpeed) RC_APPLY_FLOAT(SprintSpeed) RC_APPLY_FLOAT(CrouchSpeed)
	RC_APPLY_INT(MaxHP)
	RC_APPLY_FLOAT(StaminaSprintTime) RC_APPLY_FLOAT(StaminaRegenTime) RC_APPLY_FLOAT(ExhaustSlowTime)
	RC_APPLY_FLOAT(NoiseCrouch) RC_APPLY_FLOAT(NoiseWalk) RC_APPLY_FLOAT(NoiseSprint)
	RC_APPLY_FLOAT(NoisePistol) RC_APPLY_FLOAT(NoiseGlass) RC_APPLY_FLOAT(NoiseTripwireBlast)
	RC_APPLY_FLOAT(NoiseVaultAlarm) RC_APPLY_FLOAT(NoiseSiren)
	RC_APPLY_FLOAT(LoudThresholdRadius) RC_APPLY_FLOAT(NoiseMeterDecayTime)
	RC_APPLY_FLOAT(ZombieWanderSpeed) RC_APPLY_FLOAT(ZombieInvestigateSpeed) RC_APPLY_FLOAT(ZombieChaseSpeed)
	RC_APPLY_FLOAT(ZombieChaseSpeedRunner) RC_APPLY_FLOAT(ZombieChaseSpeedBrute)
	RC_APPLY_FLOAT(WolfChaseSpeed)
	RC_APPLY_FLOAT(HordeChaseMultWalker) RC_APPLY_FLOAT(HordeChaseMultRunner)
	RC_APPLY_FLOAT(HordeChaseMultBrute) RC_APPLY_FLOAT(HordeChaseMultWolf)
	RC_APPLY_FLOAT(ZombieSightRange) RC_APPLY_FLOAT(ZombieSightHalfAngle) RC_APPLY_FLOAT(ZombieSightCovered)
	RC_APPLY_FLOAT(ZombieAttackRange) RC_APPLY_FLOAT(ZombieAttackDamage)
	RC_APPLY_FLOAT(ZombieAttackCooldown) RC_APPLY_FLOAT(ZombieReturnTime)
	RC_APPLY_FLOAT(CoverNoiseMultiplier)
	RC_APPLY_FLOAT(TrapDamage)
	RC_APPLY_FLOAT(CollapseRadius) RC_APPLY_FLOAT(CollapseDelay)
	RC_APPLY_FLOAT(GlassRadius) RC_APPLY_FLOAT(GlassCooldown)
	RC_APPLY_FLOAT(GasRadius) RC_APPLY_FLOAT(GasDetonationDelay) RC_APPLY_FLOAT(GasKillRange)
	RC_APPLY_FLOAT(CanalRadius) RC_APPLY_FLOAT(CanalPulseCycle) RC_APPLY_FLOAT(CanalResidualDps)
	RC_APPLY_FLOAT(SniperRadius) RC_APPLY_FLOAT(SniperExposureTime) RC_APPLY_FLOAT(SniperDecayMultiplier)
	RC_APPLY_FLOAT(TripwireRadius) RC_APPLY_FLOAT(TripwirePromptRange) RC_APPLY_FLOAT(TripwireKillInset)
	RC_APPLY_FLOAT(CraneRadius) RC_APPLY_FLOAT(CraneScreechDelay)
	RC_APPLY_INT(PistolMagSize) RC_APPLY_FLOAT(MedkitHeal)
	RC_APPLY_FLOAT(WedgeMinDist) RC_APPLY_FLOAT(WedgeMaxDist)
#undef RC_APPLY_FLOAT
#undef RC_APPLY_INT
	return false;
}

void URCBalanceData::AppendAllRows(TArray<FString>& OutLines) const
{
#define RC_ROW_FLOAT(Name) OutLines.Add(FString::Printf(TEXT(#Name ",%f"), Name));
#define RC_ROW_INT(Name) OutLines.Add(FString::Printf(TEXT(#Name ",%d"), Name));
	RC_ROW_FLOAT(WalkSpeed) RC_ROW_FLOAT(SprintSpeed) RC_ROW_FLOAT(CrouchSpeed)
	RC_ROW_INT(MaxHP)
	RC_ROW_FLOAT(StaminaSprintTime) RC_ROW_FLOAT(StaminaRegenTime) RC_ROW_FLOAT(ExhaustSlowTime)
	RC_ROW_FLOAT(NoiseCrouch) RC_ROW_FLOAT(NoiseWalk) RC_ROW_FLOAT(NoiseSprint)
	RC_ROW_FLOAT(NoisePistol) RC_ROW_FLOAT(NoiseGlass) RC_ROW_FLOAT(NoiseTripwireBlast)
	RC_ROW_FLOAT(NoiseVaultAlarm) RC_ROW_FLOAT(NoiseSiren)
	RC_ROW_FLOAT(LoudThresholdRadius) RC_ROW_FLOAT(NoiseMeterDecayTime)
	RC_ROW_FLOAT(ZombieWanderSpeed) RC_ROW_FLOAT(ZombieInvestigateSpeed) RC_ROW_FLOAT(ZombieChaseSpeed)
	RC_ROW_FLOAT(ZombieChaseSpeedRunner) RC_ROW_FLOAT(ZombieChaseSpeedBrute)
	RC_ROW_FLOAT(WolfChaseSpeed)
	RC_ROW_FLOAT(HordeChaseMultWalker) RC_ROW_FLOAT(HordeChaseMultRunner)
	RC_ROW_FLOAT(HordeChaseMultBrute) RC_ROW_FLOAT(HordeChaseMultWolf)
	RC_ROW_FLOAT(ZombieSightRange) RC_ROW_FLOAT(ZombieSightHalfAngle) RC_ROW_FLOAT(ZombieSightCovered)
	RC_ROW_FLOAT(ZombieAttackRange) RC_ROW_FLOAT(ZombieAttackDamage)
	RC_ROW_FLOAT(ZombieAttackCooldown) RC_ROW_FLOAT(ZombieReturnTime)
	RC_ROW_FLOAT(CoverNoiseMultiplier)
	RC_ROW_FLOAT(TrapDamage)
	RC_ROW_FLOAT(CollapseRadius) RC_ROW_FLOAT(CollapseDelay)
	RC_ROW_FLOAT(GlassRadius) RC_ROW_FLOAT(GlassCooldown)
	RC_ROW_FLOAT(GasRadius) RC_ROW_FLOAT(GasDetonationDelay) RC_ROW_FLOAT(GasKillRange)
	RC_ROW_FLOAT(CanalRadius) RC_ROW_FLOAT(CanalPulseCycle) RC_ROW_FLOAT(CanalResidualDps)
	RC_ROW_FLOAT(SniperRadius) RC_ROW_FLOAT(SniperExposureTime) RC_ROW_FLOAT(SniperDecayMultiplier)
	RC_ROW_FLOAT(TripwireRadius) RC_ROW_FLOAT(TripwirePromptRange) RC_ROW_FLOAT(TripwireKillInset)
	RC_ROW_FLOAT(CraneRadius) RC_ROW_FLOAT(CraneScreechDelay)
	RC_ROW_INT(PistolMagSize) RC_ROW_FLOAT(MedkitHeal)
	RC_ROW_FLOAT(WedgeMinDist) RC_ROW_FLOAT(WedgeMaxDist)
#undef RC_ROW_FLOAT
#undef RC_ROW_INT
}
