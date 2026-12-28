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
  - Blockout model. Needs an Ashen Forge version.
  - Hand grips are still the Super Shotgun's, from when it borrowed that model. Check them on its own model.
- [ ] **Bone Die**
  - Blockout model. Needs an Ashen Forge version.
  - Nobody has read a landed die in the game to confirm the face on top matches the roll.
- [ ] **Greatsword**
  - Blockout model in the game. An older Ashen Forge greatsword exists, but it is not the current design.
  - The combined version (two swings, a 5.5 m stab, a held whirlwind) is on `feature/greatsword-vendetta`, not on main yet.
  - Steering during the whirlwind has not been tried by hand.

- [ ] **Freeze Ray** (new, 2026-12-22)
  - Blockout model. Needs an Ashen Forge version.
  - The left hand's grip is not fitted.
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
- [ ] **Railcannon**
- [ ] **Axe**
- [ ] **Coin**
  - Ready for Quinn: works like ULTRAKILL's coin (2026-12-27). Switching to its slot throws one, and so does each press of the slot key or click; the Assault Rifle, Machine Gun, Hand Cannon, Sniper Rifle and Railcannon ricochet off it. Checked with `PressureWeaponShots 12`, and with a joined player at 100 ms of lag each way (`PressureNetDrill coin`).
  - Not yet played by hand. The throw's speed and arc and the 45 cm hit reach are first guesses.
  - Its ring and the glint at the top of its arc are the shared blade sound, pitched up. Needs its own.
  - No frame-time numbers yet.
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
