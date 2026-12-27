# Pressure | AshenForgeDark arsenal

The [AshenForge folder](AshenForge/) contains 19 weapons and 10 parts in the darker Ashen Forge style. Each model has its own folder with a Blender scene, a static FBX and a 384 × 384 preview. The previews use the saved blockout cameras and Cycles studio lighting. Small pieces such as the chain links keep their original framing.

| [TrickCleaver](AshenForge/TrickCleaver/) | [StakeGun](AshenForge/StakeGun/) | [ReactorOrb](AshenForge/ReactorOrb/) |
| --- | --- | --- |
| ![Split blade and hinge](AshenForge/TrickCleaver/TrickCleaver_preview.png) | ![Steel stake and twin rails](AshenForge/StakeGun/StakeGun_preview.png) | ![Open chamber and hot core](AshenForge/ReactorOrb/ReactorOrb_preview.png) |

## Rebuild

Run from the repository root in PowerShell. The builder overwrites the selected styled files and refreshes the shared palette. It uses the geometry functions in [build_weapon_blockouts.py](../Weapons/build_weapon_blockouts.py) and reads the existing blockout scenes for their transforms and cameras. Its import filter prevents the blockout script from writing files.

```powershell
$blender = 'C:\Users\Quinn\AppData\Local\Programs\blender-5.3.1-windows-x64\blender.exe'
$builder = 'Pressure/ArtSource/Styled/build_ashen_forge.py'

# Full arsenal
& $blender -b --factory-startup --python-exit-code 1 --python $builder

# Subset, using exact model names
& $blender -b --factory-startup --python-exit-code 1 --python $builder -- StakeGun Stake ReactorOrb ReactorCore

# Check the entire set, including FBX reimports
& $blender -b --factory-startup --python-exit-code 1 --python Pressure/ArtSource/Styled/tests/check_ashen_forge.py
```

The builder follows the blockout registry. Grapple belongs to a separate builder. Parts and alternate forms are independent entries, so include them explicitly in a subset. Rebuild the whole set after changing the palette. The role overrides follow primitive order within each source function.

The source frame uses metres, +X forward and +Z up. Plates, bevels, rivets and inlays belong to the same mesh as the source shapes. The builder preserves each saved pivot and calls the blockout FBX exporter. The test compares object names, transforms, camera settings, per-axis bounds (5% tolerance), triangles and material slots with the source files or palette. It checks the exported mesh name, pivot, world bounds and materials again after import.

## Material instances

`Scripts/import_weapon_blockouts.py` imports this set by default. It builds one `MI_AF_<Slot>` instance of `M_Weapon_Base` per slot from `palette.json` and imports each model as `SM_<Name>_Rough`, the asset name the game already loads. Run `Scripts/import_weapon_assets.py` first, once, so the master material exists.

Use [palette.json](AshenForge/palette.json) for the six shared slots in the order below. Hex colors are sRGB. Convert them to linear RGB before multiplying emissive color by strength. The pitting, bump and reactor's view-dependent falloff are Blender shader effects. Recreate those in Unreal if desired. The FBX carries geometry and slot assignments.

| Slot | Base | Roughness | Metallic | Emission | Strength |
| --- | --- | ---: | ---: | --- | ---: |
| AF_Iron | `#393130` | 0.43 | 0.67 | `#000000` | 0 |
| AF_Copper | `#693F31` | 0.34 | 0.76 | `#000000` | 0 |
| AF_Edge | `#7D6A5B` | 0.29 | 0.76 | `#000000` | 0 |
| AF_Ember | `#FF3302` | 0.25 | 0.15 | `#FF3302` | 2.45 |
| AF_Rune | `#FF9F18` | 0.27 | 0.04 | `#FF9F18` | 7 |
| AF_Grip | `#302125` | 0.61 | 0.06 | `#000000` | 0 |

**Fire color rule.** Keep the forge seams and broad rune cuts red-orange. Use the hot rune color sparingly at the centers of marks and fissures. FlameArm and other fire weapons use yellow-gold `#FFD438` with white-hot `#FFF9DD` cores for active flames. Their hardware keeps the shared ember palette.

## Preview index

**Firearms**  
[AssaultRifle](AshenForge/AssaultRifle/AssaultRifle_preview.png) · [HandCannon](AshenForge/HandCannon/HandCannon_preview.png) · [Shotgun](AshenForge/Shotgun/Shotgun_preview.png) · [SuperShotgun](AshenForge/SuperShotgun/SuperShotgun_preview.png) · [Nailgun](AshenForge/Nailgun/Nailgun_preview.png) · [Railcannon](AshenForge/Railcannon/Railcannon_preview.png) · [LightningGun](AshenForge/LightningGun/LightningGun_preview.png)

**Launchers and arms**  
[GrenadeLauncher](AshenForge/GrenadeLauncher/GrenadeLauncher_preview.png) · [StakeGun](AshenForge/StakeGun/StakeGun_preview.png) · [ReactorOrb](AshenForge/ReactorOrb/ReactorOrb_preview.png) · [RocketArm](AshenForge/RocketArm/RocketArm_preview.png) · [FlameArm](AshenForge/FlameArm/FlameArm_preview.png)

**Melee and utility**  
[TrickCleaver](AshenForge/TrickCleaver/TrickCleaver_preview.png) · [Axe](AshenForge/Axe/Axe_preview.png) · [Greatsword](AshenForge/Greatsword/Greatsword_preview.png) · [Knives](AshenForge/Knives/Knives_preview.png) · [Shoto](AshenForge/Shoto/Shoto_preview.png) · [ChainWhip](AshenForge/ChainWhip/ChainWhip_preview.png) · [Coin](AshenForge/Coin/Coin_preview.png)

**Parts and alternate forms**  
[GrenadeShell](AshenForge/GrenadeShell/GrenadeShell_preview.png) · [Stake](AshenForge/Stake/Stake_preview.png) · [ReactorCore](AshenForge/ReactorCore/ReactorCore_preview.png) · [TrickCleaverLong](AshenForge/TrickCleaverLong/TrickCleaverLong_preview.png) · [ShotoSheath](AshenForge/ShotoSheath/ShotoSheath_preview.png) · [KusaHandle](AshenForge/KusaHandle/KusaHandle_preview.png) · [KusaSickle](AshenForge/KusaSickle/KusaSickle_preview.png) · [KusaBall](AshenForge/KusaBall/KusaBall_preview.png) · [KusaLink](AshenForge/KusaLink/KusaLink_preview.png) · [KusaLinkGold](AshenForge/KusaLinkGold/KusaLinkGold_preview.png)
