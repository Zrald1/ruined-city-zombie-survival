#include <cassert>
#include <cstdio>
#include "../Source/SoldierKit/WeaponLogic.h"
int main(){
  FWeaponState w;
  assert(w.TryFire() && w.Mag==29);
  assert(!w.TryFire());                 // fire-rate limit
  w.Tick(0.2f); assert(w.TryFire());
  assert(w.StartReload() && !w.TryFire() && !w.StartReload());
  w.Tick(1.f); assert(w.Mag==28); w.Tick(1.1f); assert(w.Mag==30 && w.Reserve==88);
  w.Mag=0; w.Reserve=5; w.Tick(1); assert(!w.TryFire()); w.StartReload(); w.Tick(3); assert(w.Mag==5 && w.Reserve==0 && !w.StartReload());
  w.Reserve=9; w.StartReload(); w.CancelReload(); w.Tick(3); assert(w.Mag==5);
  puts("all weapon tests passed");
}
