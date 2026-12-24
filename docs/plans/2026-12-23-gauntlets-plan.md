# Gauntlets: build plan

**Goal:** a new weapon with a tap shove, a charged push, and an uppercut or ground pound picked by where you look.
**Spec:** `docs/plans/2026-12-23-gauntlets-design.md`. **Branch:** `feature/gauntlets`, on top of `feature/wall-ice` (PR #55).
**Approach:** pure rules in a header with unit tests; the server runs the attacks on timers and moves people with `ServerLaunch`,
as the Greatsword does. Paths below are under `Pressure/Source/Pressure/` unless they start elsewhere.

## Constraints

- The server decides hits, cooldowns and launches. All three cooldowns allow 0.2 s of early arrival, like the whirlwind.
- Damage shares are of `FPressureRules::Damage(rank)`. One attack is one combo hit (`bCountHit` on the first victim only).
- No attack goes through walls (`PressureCombat::CanSee`), hits friends or hurts its owner.
- Reduce motion: no camera punch or charge shake.
- Never commit `.agents/`, `.codex/`, `Microsoft/`, `graphify-out/`. Commit only when the user asks.
- Don't build while the user has the game open. Dev scripts and logs stay in `D:\Game Projects\FPS_Game-dev`.

## Task 1: Rules

Create `Weapons/PressureGauntlets.h` (`FPressureGauntletRules`), `Tests/PressureGauntletsTest.cpp` (`Pressure.Gauntlets.*`).

- `enum class EMove : uint8 { Shove, Ram, Uppercut, Slam }`
- `EMove AltMove(const FVector& Aim)`: Slam when the aim is more than 20 degrees below level, else Uppercut.
- `float Charge(float Held)`: 0 up to 0.2 s, then linear to 1 at 1 s. `EMove PushMove(float Held, bool bRamReady)`: Ram if Held >= 0.2 and ready, else Shove.
- `float ServerCharge(float Claimed, float ServerHeld)`: the claim, never more than `Charge(ServerHeld + 0.15)`.
- `RamDistance(C)` 400 to 1000; `RamDamage(C)` 1.5 to 2.5; `RamSpeed` 3000; `WallWithin` 600; `WallDamage` 1.
- `UppercutLift(float Gravity)` = sqrt(2 * Gravity * 450).
- `FVector SlamDir(Aim)`: the aim, steepened to at least 45 degrees down, so a shallow look is not a long flight. `SlamSpeed` 3000, `SlamMaxTime` 1.5.
- `SlamRadius(Fall)` 300 to 600, `SlamDamage(Fall)` 1 to 2.5, both full at 800; `SlamFalloff(Dist, Radius)` 1 in the middle to 0.5 at the edge, 0 past it.
- `Cooldown(EMove)`: 0.6, 4, 6, 6.

Tests, written first: aim at +60, 0, -19 -> Uppercut; -21, -90 -> Slam. Held 0.1 -> Shove; 0.5 -> Ram when ready, Shove when not;
1 s and 3 s both charge 1. A claim of 1 after 0.3 s on the server is cut. Lift at gravity 1225 is 1050. Fall 0 / 800 / 2000 gives
radius 300 / 600 / 600 and damage 1 / 2.5 / 2.5; negative fall counts as 0. `SlamDir` straight down stays; 20 degrees becomes 45.

## Task 2: The weapon exists

Add `EPressureWeapon::Gauntlets` after `FreezeRay` and fill every per-weapon table: spec
`{ "GAUNTLETS", "FIST", Melee, 1, 0, 0.6, 300, not piercing, not per press }`, tier 6, hit words `RUNG` / `HAMMERED`, `PressureShake.h`,
`PressureLoadout.cpp`, `UI/PressureWeaponCard.h`, HUD colour, block sizes, grips, swing keys, the test pickup in `PressureGameMode.cpp`.
Extend the counts in `PressureArsenalTest.cpp` and `PressureLoadoutTest.cpp`.

Card: "Tap to shove, hold and let go to ram them into a wall. Alt fire: an uppercut, or look down for a ground pound."

Check: `Pressure.Arsenal`, `Pressure.Loadout` pass; it can be equipped in any slot.

## Task 3: Shove and ram

Create `Weapons/PressureArsenalGauntlets.cpp` (`UPressureArsenalComponent` methods).

- `FirePressed` starts a charge instead of setting `bTriggerHeld`; `FireReleased` sends it. RPCs: `ServerGauntletHold(bool)`, `ServerGauntletPush(FVector_NetQuantizeNormal Dir, float Charge)`.
- Alt fire, a weapon switch, stagger, a mantle, or death drops the charge.
- Shove: enemies within 300 cm in the Greatsword's arc, launched 700 out and 150 up, damage 0.8.
- Ram: tick as `ServerStabTick` does (`RushRoom`, `EnemyAhead`), flat when on the ground and looking down. The first enemy ends it, launched 1500 out and 250 up.
- Wall hit: follow the victim for up to 0.6 s and 600 cm. The level within 80 cm in the launch direction gives one more strike (`WallDamage`, not counted), a shake and `MulticastWallHit`. Never twice.

## Task 4: Uppercut and slam

- `AltFirePressed` picks `AltMove` from the control rotation and sends `ServerGauntletAlt(EMove, Dir)`. The server works the move out again from `Dir` and refuses a mismatch. A move on cooldown does nothing and never becomes the other.
- Uppercut: you and enemies within 300 cm in front get the lift; you keep your horizontal speed. Damage 1.5.
- Slam: from the ground, a 350 up hop for 0.25 s first. Then `ServerLaunch(SlamDir * SlamSpeed)` every tick until you land or 1.5 s pass (then it ends with no shockwave). Fall is counted from the highest point. The landing hits enemies within `SlamRadius` and 200 cm of height, launched 400 up.
- Switching away, stagger or death ends the dive.

## Task 5: Dummies react

`APressureTarget::ServerKnock(const FVector& Velocity)`: a simple arc with gravity 1225, stopped by walls and floors with a capsule sweep,
ending on the ground. Only the Gauntlets call it. Movement already replicates. This lets one player try every move, the wall hit included.

## Task 6: Two hands

- A second mesh for the left hand in your view and on the body, shown only for this weapon. Assets: `/Game/Pressure/Arsenal/Gauntlets/SM_Gauntlets_Rough` (right) and `/Game/Pressure/Arsenal/GauntletsLeft/SM_GauntletsLeft_Rough`. Until Astra's arrive, blocks.
- `UPressureBodyMesh::SleeveAxis` becomes one per side, so both gloves are enclosed; the Flame Arm and Rocket Arm keep today's result.
- Motions: shoves alternate hands, the ram is the right fist, the uppercut rises with the right, the slam uses both. While charging, the right fist draws back and `GlowStrength` rises. V moves the left gauntlet with the punch.

## Task 7: HUD, sound, effects

Charge bar at the crosshair; three cooldown lines like the whirlwind's; a dust ring sized to the real shockwave radius; existing `S_Heavy`
pitched down for the toll. A bell sound can follow later.

## Task 8: Check it

- All tests, in the two parallel halves (`suite.sh`). `PressureWeaponShots 9`: held, charging, each move, at 16:9, 16:10 and 21:9.
- `PressureNetDrill gauntlets`: a joined player at 100 ms does each move; record corrections and compare with the Greatsword's stab.
- Look at the result, back up, update `docs/plans/weapon-checklist.md` (never tick it), then the user plays it.

## Most likely to go wrong

- Letting go of a charge during a switch, or as you die: nothing fires, and no charge is kept.
- Slamming off the map or onto a moving platform: the dive ends by time, and does not lock you out.
- Uppercut under a low ceiling, and a ram started against a wall: no sticking, no victim pushed through the level.
- A victim killed by the ram before the wall hit: no second strike and no crash.
- Ramming someone who is being hooked, reeled or on a wall run: the launch wins.

Each gets a test where it is pure rules, else a step in Task 8's drill.
