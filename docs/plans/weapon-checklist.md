# Weapon checklist

Which weapons still need work, for Quinn and for any agent working on them. New weapon ideas are in [weapon-roadmap.md](weapon-roadmap.md).

Last checked against the code and assets: 2026-12-21.

## Rules

- **Only Quinn ticks a box.** A ticked box means Quinn considers the weapon perfect. Agents never tick or untick one, even when every item under it is done and all tests pass.
- **Agents keep the items under each weapon up to date.** Add a problem when you find one. When you finish an item, put `Ready for Quinn:` in front of it and say how you checked it. Quinn removes it or sends it back.
- **A ticked weapon is finished.** Don't change how it plays, looks or sounds unless Quinn asks.
- "Nothing known" means nobody has written down a problem. It does not mean the weapon has been checked.

## Known work, weapon by weapon

"Blockout" is a rough model in plain colours. The finished models use the Ashen Forge style (`Pressure/ArtSource/Styled/`).

### Most work left

- [ ] **Chain Hook**
  - Blockout model, for both the held weapon and the thrown hook head. Needs an Ashen Forge version.
  - In your own view, the held hook hangs below the bottom of the screen.
  - Hand grip not fitted: it uses the default grip.
  - Firing borrows the grapple's launch sound.
- [ ] **Machine Gun**
  - Blockout model. Needs an Ashen Forge version.
  - Both hand grips are guesses: the right one is the Assault Rifle's.
- [ ] **Sniper Rifle**
  - Blockout model. Quinn plans to redesign it.
  - Both hand grips are guesses: the right one is the Assault Rifle's.
- [ ] **Sawed-Off**
  - Its kick only nudges you now: 350 cm/s, was 900 (2026-12-27).
  - Blockout model. Needs an Ashen Forge version.
  - Hand grips are still the Super Shotgun's, from when it borrowed that model. Check them on its own model.
- [ ] **Bone Die**
  - Blockout model. Needs an Ashen Forge version.
  - Nobody has read a landed die in the game to confirm the face on top matches the roll.
- [ ] **Greatsword**
  - Blockout model in the game. An older Ashen Forge greatsword exists, but it is not the current design.
  - The combined version (two swings, a 5.5 m stab, a held whirlwind) is on main.
  - The two swings lay the blade over and cut right across the view, off screen at both ends (2026-12-27), with a thin, brief trail; before, it stayed upright and slid sideways.
  - Steering during the whirlwind has not been tried by hand.

- [ ] **Freeze Ray** (new, 2026-12-22)
  - Blockout model. Needs an Ashen Forge version.
  - The left hand's grip is not fitted.
  - A heavy hit on someone at full Chill (their bar turns white) shatters the ice for double damage and clears their Chill (2026-12-27). The amount is a first guess.
  - Ice laid right under a joined player nudges them (up to about 9 cm at 100 ms of lag).
  - Its beam has not been checked as seen on another player.
  - Wall ice (2026-12-23) stops you sinking on a wall run. Not yet played by hand.
- [ ] **Gauntlets** (new, 2026-12-23)
  - Blockout models, one for each hand. Need an Ashen Forge version.
  - Not yet played by hand.
  - The bell sound of a hit is the shared heavy hit, pitched down. Needs its own.
  - A joined player at 100 ms of lag is pulled back up to about 1.5 m when a ram ends, much like the Greatsword's stab.

### Finished model, picture added 2026-12-27

- [ ] **Hand Cannon**
- [ ] **Super Shotgun**
- [ ] **Nailgun**
- [ ] **Rocket Arm**
  - Your own rocket throws you harder: 1300 cm/s at the centre, was 900, and hurts you twice as much (2026-12-27). The Grenade Launcher and Reactor Orb still push 900.
- [ ] **Railcannon**
- [ ] **Axe**
- [ ] **Coin**
- [ ] **Grenade Launcher**
- [ ] **Stake Gun**
- [ ] **Reactor Orb**
- [ ] **Grapple** (its model is a separate set, not Ashen Forge)

### Finished model and menu picture

- [ ] **Lightning Gun**
  - Its sound is a repeating crackle, not a steady beam.
- [ ] **Assault Rifle**: nothing known
- [ ] **Shotgun**: nothing known
- [ ] **Throwing Knives**: nothing known
- [ ] **Kusarigama** (`ChainWhip` in code): nothing known
- [ ] **Flame Arm**: nothing known
- [ ] **Trick Cleaver**: nothing known

### Not in the loadout

- [ ] **Melee** (everyone has it on V; replaced the Shoto on 2026-12-21)
  - The punch moves the hand in code. It has no animation of its own.
  - Its swish and thud are the shared throw and heavy sounds.
  - Not tested with two players.

## Work that covers many weapons

- **Two-player testing.** No recent weapon has been tested in a match with two players: Chain Hook, Machine Gun, Sniper Rifle, Sawed-Off, Bone Die, Greatsword, Freeze Ray and Gauntlets.
- **Hit feel (2026-12-27).** Big hits have their own lower sound, and hit sounds climb with the combo. Melee hits shake and kick the view by weapon, enemies flinch, and killed bodies fly. The numbers are first guesses, all in `Combat/PressureHitFeel.h`. Not tested with two players.
- **Camera feel (2026-12-27).** Each gun kicks the view up and back at its own strength and recovery (`FireKick` in `PressureShake.h`), and the zoom punches, charge-up and dash zoom sit beside it. First guesses. Measure them with the console command `PressureWeaponShots 12`.
- **Menu pictures.** All 26 loadout weapons have one (2026-12-27). Render a new or changed model's with `Pressure/ArtSource/UI/build_loadout_icons.py`. The untextured blockouts show as plain grey.
- **Sounds.** All the weapons share a small set of firing sounds, played at different pitches, so many sound alike. The list is `Sounds[]` in `PressureArsenalComponent.cpp`. Quinn decides which weapons need their own.

## Where things are

| What | Where |
|---|---|
| Numbers for each weapon (damage, rate, range) | `Specs[]` in `Pressure/Source/Pressure/Weapons/PressureArsenal.cpp` |
| Hand grips and how a weapon is held | `Grip`, `SupportGrip`, `HeldPose` in `Weapons/PressureArsenal.h` |
| Models in the game | `Pressure/Content/Pressure/Arsenal/<name in code>/` |
| Model sources and import steps | `Pressure/ArtSource/README.md` |
| Screenshots of past checks | `production/qa/evidence/` |
| Rules for finishing any change | `docs/pressure-engineering.md`, "Done means" |
