# ArtSource: the Blender files

Everything here is a source file you can open in Blender. Nothing in this folder is loaded by the game directly: models and animations are imported into `Content/` with the scripts in `Scripts/`.

## Weapons: `Weapons/<Weapon>/`
One folder for every weapon in the game (the names are the `EPressureWeapon` values). Each has `<Weapon>.blend`, a game-ready `SM_<Weapon>_Rough.fbx` and a preview `.png`. A weapon's extra pieces are in `<Weapon>/Parts/`.

| Folder | What it is | Extra parts (`Parts/`) |
|---|---|---|
| `AssaultRifle`, `HandCannon`, `Shotgun`, `SuperShotgun`, `Nailgun`, `RocketArm`, `Railcannon`, `FlameArm`, `Axe`, `Coin`, `Greatsword`, `Knives`, `LightningGun` | one model each | none |
| `ChainWhip` | the kusarigama, whole, with a 30-link chain (8 from the pommel to a coil well forward of the right hand, 16 coiled for the left hand, 6 hanging to the ball). The layout is `kusa_chain_points()` in the build script and `KusaCoilLink` etc. in `PressureArsenal.h`; keep them in step | `KusaHandle` (handle, stays in your hand when it is thrown), `KusaSickle` (the thrown sickle), `KusaBall` (the black weight tossed in the F inspect), `KusaLink` and `KusaLinkGold` (chain links) |
| `GrenadeLauncher` | short, wide barrel with a fluted drum | `GrenadeShell` (round-nosed projectile) |
| `StakeGun` | twin rails with a barbed stake loaded on top | `Stake` (the same stake in flight) |
| `ReactorOrb` | heavy launcher with an exposed cyan core | `ReactorCore` (the core in flight) |
| `TrickCleaver` | short cleaver with a notched spine (0.77 m) | `TrickCleaverLong` (the same blade on an extended shaft, 1.54 m overall) |
| `Grapple` | the wrist launcher, three levels (`SM_Grapple_L1` to `L3`) | none |

- Rebuild the rough weapons with `blender -b --factory-startup --python ArtSource/Weapons/build_weapon_blockouts.py`. To rebuild a subset, list each weapon and part explicitly, e.g. `PRESSURE_BLOCKOUT_ONLY=StakeGun,Stake`. The Grapple comes from `build_weapons.py`. **Running a script overwrites the `.blend`, so keep hand edits in a copy or stop using the script for that weapon.**
- Bring a model into Unreal: `Scripts/import_weapon_blockouts.py` (and `Scripts/import_weapon_assets.py` for the Grapple). It imports the darker Ashen Forge set from `Styled/AshenForge` by default. To import these rough blockouts instead, set `PRESSURE_ART_STYLE=Blockout`.
- Checks: `Weapons/tests/`.

## Characters: `Characters/`
- `Dummy/Dummy.blend` is the training dummy, one named object per part (robe, hood, belt, arms, ...), same sizes as `Source/Pressure/Weapons/PressureTarget.cpp`. `SM_Dummy.fbx` and `Dummy.png` are beside it.
- `Player/Player.blend` is the player body: the Unreal mannequin with its armature, taken from `Animations/Mannequin/SKM_Manny_Simple.fbx`.
- Both come from `Characters/build_characters.py`.
- **The dummy comes from `Dummy.blend`.** `build_characters.py` also writes each part to `Dummy/Parts/SM_Dummy_<Part>.fbx`; `Scripts/import_dummy.py` imports them to `/Game/Pressure/Dummy/`, and `APressureTarget` builds the dummy from those meshes. After editing the `.blend`, re-export the parts and re-run the import (editor closed).
- The player is not read yet: the game uses the mannequin asset in the project, so editing `Player.blend` changes nothing until it is re-imported. The one exception is the grip: `Player/build_grip_pose.py` adds a posed copy of the mannequin (collection "Grip preview", action `Grip_Kusa`, preview `GripPreview.png`) with the fingers curled round the kusarigama handle, and `PressureGripPose.h` repeats its curl angles for the live bones (`UPressureBodyMesh::ApplyGrip`).
- Your own first-person hands are the mannequin's real arms (`PressureViewArms`): they are reached to the weapon grip and the kusarigama coil each frame, so no hand model is invented. The old glove mesh (`LeftHand`) has been removed.
- The slash that melee weapons cut in walls (`M_WallDent`) and the bullet holes guns leave (`M_BulletHole`) are made by `Scripts/make_wall_dent_material.py`.

## Animations: `Animations/`
`A_Inspect_LeftHand`, `A_Inspect_RightHand` (the F inspect), each `.blend` plus `.fbx`. Built by `build_inspect_anims.py`; imported by `Scripts/import_inspect_anims.py`. `Mannequin/` holds the exported mannequin and its idle clip.

## Other
`UI/` (HUD art), `Fonts/` (the PressureTech font).
