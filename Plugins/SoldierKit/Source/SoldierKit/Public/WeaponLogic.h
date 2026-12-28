#pragma once
// Engine-free ammo / fire-rate / reload rules (unit tested in Tests/).
struct FWeaponState
{
    int MagSize = 30, Mag = 30, Reserve = 90;
    float Interval = 0.1f, ReloadTime = 2.0f;
    float Cooldown = 0.f, ReloadLeft = 0.f;

    bool IsReloading() const { return ReloadLeft > 0.f; }
    bool TryFire()
    {
        if (IsReloading() || Cooldown > 0.f || Mag <= 0) return false;
        --Mag; Cooldown = Interval; return true;
    }
    bool StartReload()
    {
        if (IsReloading() || Mag >= MagSize || Reserve <= 0) return false;
        ReloadLeft = ReloadTime; return true;
    }
    void CancelReload() { ReloadLeft = 0.f; }
    void Tick(float Dt)
    {
        Cooldown = Cooldown > Dt ? Cooldown - Dt : 0.f;
        if (!IsReloading()) return;
        ReloadLeft -= Dt;
        if (ReloadLeft > 0.f) return;
        ReloadLeft = 0.f;
        const int Need = MagSize - Mag;
        const int Take = Need < Reserve ? Need : Reserve;
        Mag += Take; Reserve -= Take;
    }
};
