# Asset ledger — Ruined City UE 5.9 port

Terms checked before use. NoAI/unclear excluded. Generated concept art is
session-made (no license risk). CC0/QAL/Fab terms recorded per item.

## Status key

- VERIFIED-PARENT: fetched live by the parent this session.
- VERIFIED-SCOUT: fetched live by the S2 acquisition child this session.
- PENDING-DOWNLOAD: shell TLS egress blocked here (schannel SEC_E_NO_CREDENTIALS);
  human grabs the URL in a browser into assets/incoming/.

## Class A — zombie character mesh (rigged + animated)

- PICK A1: Quaternius Zombie Apocalypse Kit. Page
  https://quaternius.com/packs/zombieapocalypsekit.html (VERIFIED-PARENT: badges
  CC0, 60 models, Animated check, FBX/OBJ/Blend/glTF). License: CC0
  (https://creativecommons.org/publicdomain/zero/1.0/) + site QAL v1.0
  (https://quaternius.com/license.html, VERIFIED-SCOUT) — both allow commercial
  games, no credit; QAL forbids reselling raw assets. (Kit-page badge CC0 governs this kit; QAL cited as site fallback.) March 2024, 4 enemy
  variants + spares, FBX included; rig confirmed at import. Caveat: stylized
  low-poly vs photoreal bible — accepted as mesh-swap final. PENDING-DOWNLOAD:
  FBX ZIP from the kit page Download button (no account) into assets/incoming/.
- FALLBACK A2: IRONVALE Zombie Soldier (Fab, paid).
  https://www.fab.com/listings/96764a14-90ee-4c8f-a38d-4173734c519a
  (VERIFIED-SCOUT). Fab Standard (https://www.fab.com/eula), Generated with AI:
  No. 65-bone Mixamo rig, 13 anims, 9,998 tris. Loses on price + scale/anim caveats.
- SECOND FALLBACK A3: Atlas Blocky Zombie Pack (Fab, paid).
  https://www.fab.com/listings/5f306a07-f425-480f-a84f-bb990d28c538
  (VERIFIED-SCOUT). Fab Standard, AI: No, UE5 import-verified. Loses on style clash.
- SOURCE A4: Adobe Mixamo rig/anim library (rig source, not a mesh). Terms
  VERIFIED-SCOUT via pinned Adobe FAQ: royalty-free unlimited commercial games
  with Adobe ID. Note: reference HTML's Tripo MESH stays excluded; Mixamo rigging OK.
- REJECTED A5: Sketchfab Animated Blocky Zombies FREE (CC BY 4.0) — page shows
  Generated-with-AI marker. REJECTED A6: Fab Epic Skeleton zombie series —
  AI-generated per listing. REJECTED A7: KayKit Skeletons (CC0, VERIFIED-SCOUT)
  — wrong subject (skeletons).

Zombie import (human, after download): FBX via Content Browser into
Content/Zombies/ (skeletal + anims, check Physics Asset), then set the S2
greybox mesh-swap var (ARCZombieCharacter.ZombieMesh). No retarget needed if the
zombie drives its native clips; IK-Rig retarget path documented in S2 report.

## Class B — city PBR sets (concrete/asphalt/brick/rust, all CC0)

- PICK: ambientCG 4-set (VERIFIED-SCOUT pages + license
  https://docs.ambientcg.com/license; commercial OK, no credit, may ship raw).
  PENDING-DOWNLOAD (shell blocked; use 2K-JPG zips):
  Concrete048 https://ambientcg.com/get?file=Concrete048_2K-JPG.zip ;
  Road012A https://ambientcg.com/get?file=Road012A_2K-JPG.zip ;
  Bricks097 https://ambientcg.com/get?file=Bricks097_2K-JPG.zip ;
  Metal041C https://ambientcg.com/get?file=Metal041C_2K-JPG.zip .
  Confirm normal orientation (GL vs DX) at material setup (S5).
- FALLBACK: Poly Haven 4-set (CC0 https://polyhaven.com/license, VERIFIED-SCOUT):
  asphalt_02, brown_brick_02, rusty_metal_02, concrete_floor
  (https://polyhaven.com/a/<slug>, authors/API-verified; use nor_dx for Unreal).
- ALTERNATE: Quixel Megascans on Fab (Fab Standard; price not parent-verified).

## Concept sheets (session-generated, concept/)

sheet-city.png, sheet-horde.png, sheet-squad.png, sheet-armory.png + log.md.
All 4 critic-verified vs art bible (Option A). Do not upscale/sharpen armory
text regions in S5 use. Judge all imports against these.

## Integration state

- S2 greybox: in-project SK_Mannequin as zombie body (ships only as stand-in).
- A1/B-pick import + material setup: S5 packaging (needs human downloads above).
