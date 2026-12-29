// Ruined City -- canvas HUD implementation.
#include "RCPlayerHUD.h"

#include "RCPlayerCharacter.h"
#include "RCZombieSpawner.h"
#include "SoldierCharacter.h"
#include "URCWeaponComponent.h"
#include "Engine/World.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"

void ARCPlayerHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas)
	{
		return;
	}
	const ARCPlayerCharacter* PC = Cast<ARCPlayerCharacter>(GetOwningPawn());
	const URCWeaponComponent* Weapon = PC ? PC->Weapon : nullptr;
	const float CX = Canvas->SizeX * 0.5f;
	const float CY = Canvas->SizeY * 0.5f;

	if (Weapon && Weapon->AimAlpha > 0.02f)
	{
		const float A = Weapon->AimAlpha;
		// Darken the whole view a touch, then carve the scope look.
		DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.30f * A),
			0.0f, 0.0f, Canvas->SizeX, Canvas->SizeY);
		const float R = Canvas->SizeY * 0.34f * A;
		// Tunnel view: darken everything outside the scope circle.
		const FLinearColor Dim(0.0f, 0.0f, 0.0f, 0.55f * A);
		DrawRect(Dim, 0.0f, 0.0f, CX - R, Canvas->SizeY);
		DrawRect(Dim, CX + R, 0.0f, Canvas->SizeX - (CX + R), Canvas->SizeY);
		DrawRect(Dim, CX - R, 0.0f, R * 2.0f, CY - R);
		DrawRect(Dim, CX - R, CY + R, R * 2.0f, Canvas->SizeY - (CY + R));
		DrawScopeReticle(CX, CY, R, A);
	}
	else if (!Weapon || Weapon->GetActiveSlot() == ERCWeaponSlot::Rifle)
	{
		// Hip-fire dot + short ticks: a plain crosshair while unaimed.
		// Weapon==null means a non-RC pawn (SoldierKit hero): always show it.
		const ASoldierCharacter* Soldier = Cast<ASoldierCharacter>(GetOwningPawn());
		const bool bAiming = Soldier && Soldier->IsAiming();
		const float Gap = bAiming ? 3.5f : 5.0f;
		const float Len = bAiming ? 10.0f : 14.0f;
		const FLinearColor C(0.6f, 1.0f, 1.0f, 0.9f);
		DrawRect(C, CX - 1.5f, CY - 1.5f, 3.0f, 3.0f);
		DrawLine(CX - Len, CY, CX - Gap, CY, C, 1.2f);
		DrawLine(CX + Gap, CY, CX + Len, CY, C, 1.2f);
		DrawLine(CX, CY - Len, CX, CY - Gap, C, 1.2f);
		DrawLine(CX, CY + Gap, CX, CY + Len, C, 1.2f);

		if (Soldier && Soldier->GetHitmarkerTimer() > 0.0f)
		{
			const FLinearColor HitCol(1.0f, 0.25f, 0.25f, 0.95f);
			DrawLine(CX - 10.0f, CY - 10.0f, CX - 4.0f, CY - 4.0f, HitCol, 2.0f);
			DrawLine(CX + 4.0f, CY - 4.0f, CX + 10.0f, CY - 10.0f, HitCol, 2.0f);
			DrawLine(CX - 10.0f, CY + 10.0f, CX - 4.0f, CY + 4.0f, HitCol, 2.0f);
			DrawLine(CX + 4.0f, CY + 4.0f, CX + 10.0f, CY + 10.0f, HitCol, 2.0f);
		}
	}
	DrawAmmoText(Canvas->SizeX - 380.0f, Canvas->SizeY - 65.0f);
	DrawHordeText();
	DrawHealthBar();
}

void ARCPlayerHUD::DrawHealthBar()
{
	// Only RCPlayerCharacter pawns have Health/GetHealthPercent(); the legacy
	// SoldierCharacter path (and anything else) draws nothing.
	const ARCPlayerCharacter* PC = Cast<ARCPlayerCharacter>(GetOwningPawn());
	if (!PC || !Canvas)
	{
		return;
	}
	const float Percent = FMath::Clamp(PC->GetHealthPercent(), 0.0f, 1.0f);

	// Geometry: anchored to the top-right corner of the viewport.
	const float Margin = 24.0f;
	const float BarW = 240.0f;
	const float BarH = 18.0f;
	const float BarX = Canvas->SizeX - Margin - BarW;
	const float BarY = Margin;
	const float FrameT = 1.5f;
	// Inset the fill by the frame thickness so the frame stays visible.
	const float FillX = BarX + FrameT;
	const float FillY = BarY + FrameT;
	const float FillH = BarH - FrameT * 2.0f;
	const float FillMaxW = BarW - FrameT * 2.0f;
	const float FillW = FillMaxW * Percent;

	// Dark semi-transparent backing.
	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.55f), BarX, BarY, BarW, BarH);

	// Fill colour by health band.
	FLinearColor FillColor;
	if (Percent > 0.60f)
	{
		FillColor = FLinearColor(0.15f, 0.85f, 0.25f, 0.95f);   // green
	}
	else if (Percent >= 0.30f)
	{
		FillColor = FLinearColor(0.95f, 0.62f, 0.10f, 0.95f);   // yellow / orange
	}
	else
	{
		FillColor = FLinearColor(0.92f, 0.12f, 0.12f, 0.95f);   // red
	}
	if (FillW > 0.0f)
	{
		DrawRect(FillColor, FillX, FillY, FillW, FillH);
	}

	// Thin frame: four edge rects.
	const FLinearColor Frame(0.90f, 0.90f, 0.90f, 0.85f);
	DrawRect(Frame, BarX, BarY, BarW, FrameT);                                  // top
	DrawRect(Frame, BarX, BarY + BarH - FrameT, BarW, FrameT);                   // bottom
	DrawRect(Frame, BarX, BarY, FrameT, BarH);                                   // left
	DrawRect(Frame, BarX + BarW - FrameT, BarY, FrameT, BarH);                   // right

	// Numeric health, right-aligned inside the bar in the ammo-text font style.
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	const FString Value = FString::Printf(TEXT("%.0f"), FMath::Max(0.0f, PC->Health));
	const float TextScale = 1.0f;
	float TextW = 0.0f;
	float TextH = 0.0f;
	if (Font)
	{
		GetTextSize(Value, TextW, TextH, Font, TextScale);
	}
	const float TextX = BarX + BarW - FrameT - 8.0f - TextW;
	const float TextY = BarY + (BarH - TextH) * 0.5f;
	DrawText(Value, FColor::White, TextX, TextY, Font, TextScale);
}

void ARCPlayerHUD::DrawHordeText()
{
	UWorld* World = GetWorld();
	URCZombieSpawner* Spawner = URCZombieSpawner::Get(World);
	if (!Spawner || !Canvas)
	{
		return;
	}
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	const int32 Killed = Spawner->GetTotalKilled();
	const int32 Target = FMath::Max(1, Spawner->GetHordeKillTarget());
	const int32 Alive = Spawner->GetAliveCount();
	const FString Line = FString::Printf(TEXT("KILLS %d / %d"), Killed, Target);
	DrawText(Line, FColor::White, 24.0f, 24.0f, Font, 1.4f);
	DrawText(FString::Printf(TEXT("HORDE alive %d"), Alive),
		FColor(255, 120, 90), 24.0f, 60.0f, Font, 1.2f);
	if (Spawner->IsHordeVictory())
	{
		const FString Banner = TEXT("VICTORY - HORDE ELIMINATED (10,000 KILLS)");
		const FVector2D Size = FVector2D(Canvas->SizeX, Canvas->SizeY) * 0.5f;
		DrawText(Banner, FColor::Yellow, Size.X - 320.0f, Size.Y - 160.0f, Font, 1.8f);
	}
}

void ARCPlayerHUD::DrawScopeReticle(float CenterX, float CenterY, float Radius, float Alpha)
{
	const FLinearColor Scope(0.2f, 1.0f, 0.85f, 0.95f);
	const int32 Segments = 40;
	for (int32 I = 0; I < Segments; ++I)
	{
		const float A0 = (float)I / Segments * 2.0f * PI;
		const float A1 = (float)(I + 1) / Segments * 2.0f * PI;
		DrawLine(CenterX + Radius * FMath::Cos(A0), CenterY + Radius * FMath::Sin(A0),
			CenterX + Radius * FMath::Cos(A1), CenterY + Radius * FMath::Sin(A1), Scope, 2.2f);
	}
	// Full-length crosshair + mil-dot ticks (sniper glass).
	DrawLine(0.0f, CenterY, CenterX - Radius * 0.18f, CenterY, Scope, 1.6f);
	DrawLine(CenterX + Radius * 0.18f, CenterY, Canvas->SizeX, CenterY, Scope, 1.6f);
	DrawLine(CenterX, 0.0f, CenterX, CenterY - Radius * 0.18f, Scope, 1.6f);
	DrawLine(CenterX, CenterY + Radius * 0.18f, CenterX, Canvas->SizeY, Scope, 1.6f);
	for (int32 M = 1; M <= 4; ++M)
	{
		const float Off = Radius * 0.22f * M;
		DrawLine(CenterX + Off, CenterY - 5.0f, CenterX + Off, CenterY + 5.0f, Scope, 1.4f);
		DrawLine(CenterX - Off, CenterY - 5.0f, CenterX - Off, CenterY + 5.0f, Scope, 1.4f);
		DrawLine(CenterX - 5.0f, CenterY + Off, CenterX + 5.0f, CenterY + Off, Scope, 1.4f);
		DrawLine(CenterX - 5.0f, CenterY - Off, CenterX + 5.0f, CenterY - Off, Scope, 1.4f);
	}
	DrawRect(Scope, CenterX - 2.0f, CenterY - 2.0f, 4.0f, 4.0f);
}

void ARCPlayerHUD::DrawAmmoText(float X, float Y)
{
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	if (const ASoldierCharacter* Soldier = Cast<ASoldierCharacter>(GetOwningPawn()))
	{
		const FString Line = FString::Printf(TEXT("[%s]  %d / %d%s   |   HP %.0f"),
			*Soldier->GetCurrentWeaponName().ToUpper(),
			Soldier->GetCurrentMag(), Soldier->GetCurrentReserve(),
			Soldier->IsWeaponReloading() ? TEXT("  [RELOADING]") : TEXT(""),
			Soldier->Health);
		DrawText(Line, Soldier->IsWeaponReloading() ? FColor::Yellow : FColor::Cyan, X, Y, Font, 1.2f);
		DrawText(TEXT("LMB: Shoot  RMB: Aim  R: Reload  1/2/3 or Q: Switch Gun"),
			FColor(200, 220, 230), 24.0f, Canvas->SizeY - 36.0f, Font, 0.95f);
		return;
	}
	const ARCPlayerCharacter* PC = Cast<ARCPlayerCharacter>(GetOwningPawn());
	const URCWeaponComponent* Weapon = PC ? PC->Weapon : nullptr;
	if (!Weapon)
	{
		return;
	}
	// Slot-aware readout: the old "RIFLE: MELEE ONLY" line printed even while
	// the knife or grenade was equipped, because it keyed off ammo alone.
	FString Line;
	FColor Color = FColor::Cyan;
	switch (Weapon->GetActiveSlot())
	{
	case ERCWeaponSlot::Knife:
		Line = FString::Printf(TEXT("KNIFE   |   AMMO %d/%d   Mags: %d"),
			Weapon->RoundsInMag, Weapon->MagazineSize,
			Weapon->ReserveRounds / FMath::Max(1, Weapon->MagazineSize));
		Color = FColor::White;
		break;
	case ERCWeaponSlot::Grenade:
		Line = FString::Printf(TEXT("GRENADES: %d   |   AMMO %d/%d   Mags: %d"),
			Weapon->GetGrenadeCount(), Weapon->RoundsInMag, Weapon->MagazineSize,
			Weapon->ReserveRounds / FMath::Max(1, Weapon->MagazineSize));
		Color = FColor::Yellow;
		break;
	case ERCWeaponSlot::Rifle:
	default:
		if (Weapon->RoundsInMag <= 0 && Weapon->ReserveRounds <= 0)
		{
			Line = TEXT("RIFLE: EMPTY  -  SWITCH TO KNIFE (2)");
			Color = FColor::Red;
		}
		else
		{
			Line = FString::Printf(TEXT("AMMO %d/%d   Mags: %d%s"),
				Weapon->RoundsInMag, Weapon->MagazineSize,
				Weapon->ReserveRounds / FMath::Max(1, Weapon->MagazineSize),
				Weapon->bReloading ? TEXT("  [RELOADING]") : TEXT(""));
		}
		break;
	}
	DrawText(Line, Color, X, Y, Font, 1.2f);
}
