# Freeze Ray: design

Date: 2026-12-21. Branch: `feature/freeze-ray` (from `origin/main` at `0a26e8f`).
Agreed with Quinn in conversation. Items marked *(Claude's call)* were proposed by Claude and not objected to, or settled by Claude as builder detail; they are tuning, not requirements.

## Intent

A new gun that does two jobs:

1. **Control:** a held, medium-range beam that builds **Chill** on enemies. The more Chill, the slower they move.
2. **Movement:** where the beam lands on the floor it leaves **ice**. Ice is slippery: you keep the speed you already have. A good player paints a strip and rides it to go even faster than usual.

The name: the build-up is **Chill**. Quinn found "freeze effect" long and bland. (A "Frozen" state was discussed and dropped: there is no freeze or stun at full Chill.)

## Goals

- Holding the beam on an enemy visibly slows them, capped at **50% slower** with a full Chill bar.
- Any enemy with Chill above zero shows a **blue bar over their head**, empty at 0 Chill, full at the cap.
- Chill drains once the enemy hasn't been hit for **5 seconds**.
- Firing at the floor leaves ice that **keeps your speed** (Quinn chose this over ice that *adds* speed).
- Works online: the player who paints the ice, and everyone else, agree on where it is.

## Non-goals

- No Frozen or stunned state, no loss of control, no third-person camera. (All discussed and removed.)
- Ice does not push you forward or raise the speed cap. It only stops you losing speed.
- No ice on walls or ceilings. No ice where the beam hits a player.
- No change to the other weapons.

## Anti-goals (would make it a failure even if it works)

- Ice that snaps players back online (movement correction) when they step on it.
- A slow so strong that a chilled player can't fight back or escape. 50% is the hard ceiling. Being chilled must never stop a slide or grapple dead.
- Painting ice becoming mandatory for getting around every map.
- Frame time: Pressure targets 240 fps (4.2 ms a thread). Ice patches and the bar must not show up in the frame budget.

## How it works

### The weapon

- **Name:** FREEZE RAY, short name `FRZE`. *(Claude's call)*
- **Group: Intermediate** (`Tier` 2). *(Claude's call, not objected to.)* In the code, Intermediates come from the pick menu offered on death (one pick per 5 S combos) and from pickups; Plan.md's load-time draft was never built. The Freeze Ray is the 9th Intermediate, and the pick menu only reads keys 1 to 8 (`PressurePlayerController.cpp`), so add key 9 and check the menu's height in `DrawPickChoice`. Plan.md lists the Intermediate roster by name; add the Freeze Ray there too.
- **Trying it out:** a Freeze Ray pickup in the practice gallery beside the Advanced ones (`PressureGameMode.cpp`), so it can be tested on the dummies without earning a pick. *(Claude's call)*
- **Fire mode:** `EPressureFireMode::Beam`, held, like the Lightning Gun: a trace every 0.05 s (20 a second), stops at the first enemy, never pierces.
- **Range:** 1200 cm (Lightning Gun: 1900). *(Claude's call)*
- **Damage:** a little, so it still counts as an attack for the combo: `DamageScale` 0.1 (Lightning Gun 0.15). Combo hits limited to one every `BeamHitEvery` (0.5 s), as for the Lightning Gun. *(Claude's call)*
- **Beam code:** the beam's visuals (`MulticastTracers`, `UpdateBeam`) and its fire sound are hard-coded to the Lightning Gun; they must branch per weapon.
- **Which tick makes ice:** `ServerBeam` finds the far end with a visibility trace and enemies with a separate pawn trace, and the beam passes through teammates. A tick makes ice only if it hit no enemy, and only at the visibility trace's end when that is a walkable floor. Ice may form under a teammate the beam passes through. *(Claude's call)*
- **Look:** a held beam like the Lightning Gun's but clearly different: white core, pale cyan glow, a faint frost mist along it. The Lightning Gun's beam is already blue, so the Freeze Ray must not be confused with it. *(Claude's call; exact look to the builder.)*

### Chill (on enemies)

- Each beam tick that hits an enemy adds **2.5 Chill** (0–100), so about **2 seconds** of continuous hits fills the bar. *(Claude's call)*
- **Slow:** a speed scale of `1 - 0.5 × Chill / 100`: 25% slower at half, 50% slower at full. It scales walking speed and lowers the speed a chilled player can *gain* (the horizontal cap, slide cap and grapple top speed).
- **Momentum bleeds off, it is not cut (Quinn's choice):** speed a player already has above their chilled limit drains away over about half a second instead of being clamped at once. A chilled player can finish a slide, grapple or dash, just slower. `MaxHorizontalSpeed` is a hard clamp applied after every velocity update, so Chill must not simply lower it: use a soft limit like the air cap's `Max(cap, SpeedBefore)` that then decays toward the chilled limit. *(Half a second: Claude's call.)*
- **Drain:** 5 seconds after the last Freeze Ray hit, Chill drains at 100 a second (gone within a second). A new hit stops the drain and restarts the 5-second wait. *(Quinn: 5 s. Drain speed: Claude's call.)*
- **Server decides** Chill (like damage and pressure); it is replicated to everyone, since the movement needs it on the chilled player's own machine and the bar needs it on everyone else's.
- **Death** resets Chill to 0.
- **Training dummies** (`APressureTarget`) take Chill too and show the bar, so the weapon can be tried in the gallery. They don't move, so there's no slow to see. *(Claude's call)*
- **Own screen:** a chilled player sees a faint frost edge on their screen, stronger with more Chill, static under Reduce motion. *(Claude's call)*

### The blue bar

- Drawn in `APressureHUD::DrawNameplates`, directly under the existing red pressure strip, at the same width (`S(60)`), in a pale blue.
- Shown only when Chill > 0; empty on the left at 0, full on the right at 100.
- Over dummies too: `GatherFrameActors` already collects them in `FrameTargets`; only the drawing is new.
- Checked at 16:10, 16:9 and 21:9, scaled through `S()`.

### Ice

- **Where:** when a beam tick ends on a walkable floor (the hit surface's normal is within the movement component's walkable slope), the server lays a round ice **patch, 150 cm across**, centred on the hit point. If a patch's centre is already within 50 cm, it refreshes that patch's timer instead. Holding the beam on the floor and sweeping paints a strip. *(Size and spacing: Claude's call.)*
- **Lifetime: 8 seconds**, the last second fading out. *(Claude's call, approved by Quinn.)*
- **Limit:** at most 60 patches per player; painting past that removes that player's oldest. *(Claude's call)*
- **Who it affects: everyone,** including the player who painted it and enemies. *(Approved by Quinn.)*
- **What it does (Quinn's option 1: ice keeps your speed):** while the floor point under a player is inside a patch:
  - ground friction and walking braking drop to 10% (`GroundFriction` 5.5 → 0.55, `BrakingDecelerationWalking` ×0.1), so you carry momentum and turn and stop sluggishly;
  - a slide doesn't lose speed: on ice, the slide's own friction (`SlideFriction`) and its braking (`BrakingDecelerationSliding`) are 0, and its glide timer (`SlideGlideTime`, 3 s) is paused, so the late friction never starts while you stay on ice. Without the first two, a slide would still lose about 120 cm/s every second on ice, and a short strip would give nothing (the hook is the slide branch of `CalcVelocityUncapped`);
  - nothing is added to speed, and the horizontal speed cap (1900) is unchanged.
  *(Exact percentages: Claude's call, to tune in play.)*
- **How it's built (Quinn's option 1: one object per patch):** each patch is a small replicated actor, spawned by the server. A world subsystem keeps the list of live patches, so the movement component asks "is this point on ice?" without searching the world. Patches don't tick; a timer removes each one. The client's movement reads the same replicated patches during prediction and replay, so client and server agree. A freshly painted patch reaches the painter about one network round trip late; a small correction there is acceptable, constant ones are not.
- **Look:** a frost decal that fades in quickly and fades out over the last second. No new lights or shadows. *(Claude's call)*

### The skill move (the roadmap requires one per weapon)

**Skate:** land a Freeze Ray hit while you're sliding on ice at 1200 cm/s or more. It earns a new `EPressureTrick::Skate`, at most once per slide. It rewards the intended play: paint, ride, and catch someone on the way. *(Claude's call; Quinn may want a different move.)*

## The model (done by Astra, 2026-12-21, not yet imported)

A coolant beam projector: frosted coolant tank on top, ribbed condenser barrel, caged emitter with a lens, snowflake badge, cold blue-white trim. Files: `Pressure/ArtSource/Weapons/FreezeRay/` (`FreezeRay.blend`, `FreezeRay.png`, `SM_FreezeRay_Rough.fbx`), built by `freeze_ray()` in `build_weapon_blockouts.py`, listed in `import_weapon_blockouts.py`. One mesh, 3156 triangles.

Numbers for the code, in model cm (grip top at zero, +X forward, +Z up):
- `Grip`: `Pistol(-1.8f, -6.2f, 0.287f, 2.8f, 2.4f)` (leans back 16 degrees).
- `SupportGrip` and `InspectGrip`: `{ {26, 0, -3}, UpGrip, Across, 4.f, 0.f }`.
- `ViewScale`: 0.65.
- The beam leaves along Y=0, Z=7; lens at X=42.45, front rim at X=52.48.

Import with `PRESSURE_ART_STYLE=Blockout` and `PRESSURE_BLOCKOUT_ONLY=FreezeRay`. The importer replaces every blockout's trim with the orange `MI_Weapon_Trim`; the Freeze Ray needs an exception so its trim stays blue-white (linear 0.28, 0.77, 1).

## Approaches considered

**For ice (Quinn picked 1):**
1. **One replicated actor per patch** (chosen): simple, matches pickups and projectiles, easy to test on dummies. Costs a few dozen actors per painted strip and a round-trip delay before a new patch feels slippery to the painter online. Fine for the 6-player cap.
2. One shared ice grid for the level, sending only changed cells: cheaper on the network and instant to check, but more work up front, and blocky unless the visuals are smoothed. The way to go later if ice ever covers large areas.
3. Swapping the floor's surface material: not possible for a single spot of a floor. Dropped.

**For "slippery" (Quinn picked 1):**
1. **Ice keeps your speed** (chosen): no friction loss and an endless slide glide. Rewards existing movement skill.
2. Ice gives you speed: a push forward while sliding, like a speed pad. Easier, but risks painting strips becoming the only way to travel.

**For full Chill:** a Frozen state (with a third-person camera while frozen) was designed and then removed by Quinn in favour of a 50% slow cap.

## Fitting the project's rules

- Add `FreezeRay` at the end of `EPressureWeapon`, before `Count`. Every per-weapon table has a `static_assert` that lists what's missing: spec, HitWord (plain/hot), PulloutStyle, BlockSizes, fire sound, FireTrauma, ElementWord, PathLine, the S words row, the finisher theme (`S_FinTheme_<n>`), ViewScale, Grip, SupportGrip, InspectGrip and the weapon card text (`UI/PressureWeaponCard.h`). Some of these are switches with no `static_assert`, so the build won't flag them: search for `LightningGun` to find every per-weapon spot.
- Rules in plain structs with static functions and tests (`FPressureChillRules`, `FPressureIceRules`), tests in `Source/Pressure/Tests/`. Chill and ice code in their own file pairs: `PressureArsenalComponent.cpp` is already over 2,000 lines.
- The server decides Chill and ice; clients predict only their own movement.
- A Blender blockout via `ArtSource/Weapons/build_weapon_blockouts.py`, added to `Scripts/import_weapon_blockouts.py`.
- Any new content folder loaded by path needs a `DirectoriesToAlwaysCook` line.
- Done means (from `docs/pressure-engineering.md`): builds with no new warnings, every Pressure automation test passes, screenshots of the running game, before-and-after frame numbers for anything that ticks, draws or replicates, and a commit message that says what wasn't tested (two-player is the usual gap).

## Where it is built

This PC had only Unreal 5.8; the project needs 5.9. Quinn chose to install 5.9 on the D drive (C is short of space), so the feature is built and tested on this PC.

## Left to the builder

- Exact beam, ice and frost-edge visuals, and the fire sound.
- How patches are stored and found (a grid bucket or a plain list is fine at these numbers).
- How Chill's speed scale reaches the movement component. `GetMaxSpeed` already reads a speed scale from the arsenal (`GetSwingSpeedScale`); Chill can follow that pattern, since Chill is replicated server state, not predicted input.
- Tuning numbers, once it can be played.
