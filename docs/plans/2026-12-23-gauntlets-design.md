# Gauntlets: design

Status: approved by the user 2026-12-23, name included ("Gauntlets"). Every number is a starting value to tune in play.

**Intent.** A pair of heavy gauntlets, inspired by Doomfist, for a brawler who decides where enemies go. The Greatsword cuts
through people; the Gauntlets launch them, slam them and drive them into walls.

## Asked for

- Several attacks on one weapon, like the Greatsword: an uppercut, a ground pound and a forward push.
- Right click does the uppercut or the ground pound. Looking up gives the uppercut, looking down the ground pound.
- The name: Gauntlets.

## The attacks

| Attack | Input | What it does | Cooldown |
|---|---|---|---|
| **Toll** (push), tap | Left click | A short shove, 3 m reach. You stay where you are. | None, 0.6 s between shoves |
| **Toll**, charged | Hold left click up to 1 s, let go | You fly forward 4 to 10 m by charge, stop at the first enemy and launch them. If they hit a wall within 6 m, they take a second hit. | 4 s |
| **Peal** (uppercut) | Right click, not looking down | Throws you and enemies within 3 m in front about 4.5 m up (a jump is about 2 m). | 6 s |
| **Knell** (ground pound) | Right click, looking down | You dive where you aim. Landing sends out a shockwave, 3 to 6 m wide by how far you fell, that pops enemies up. | 6 s |

- **Where "looking down" starts:** more than 20 degrees below level. Level counts as the uppercut, because you look roughly level
  at an enemy in front of you, and a right click should always do something.
- The look angle is read at the moment of the click. Turning afterwards does not change the attack.
- **Both work on the ground and in the air.** Knell from the ground is a short hop and the weakest shockwave. Peal in the air
  still lifts you.
- Peal and Knell have separate cooldowns, so uppercut, then slam, then a charged push is one combo.
- If the attack you are looking at is on cooldown, nothing happens. It never swaps to the other one.
- Holding a charge slows nothing. A right click, a weapon switch or a stagger drops it.

## Strength

Top tier, like the Greatsword. Damage follows your combo rank; as shares of a Greatsword swing:

- Shove 0.8. Charged push 1.5 to 2.5 by charge, plus 1 for the wall.
- Peal 1.5. Knell 1 to 2.5 by fall height (full from 8 m), falling to half at the edge.
- One attack counts as one combo hit, however many people it catches.
- None of them hurts you, and there is no friendly fire.

## Look and sound

- Two matching fists of dark, cracked bell metal, in the Ashen Forge style, with ember light in the cracks that flares with the charge.
- A bell toll on hits, deeper for heavier ones.
- Astra makes the models and materials. A blockout is enough to start playing.
- On the HUD: the charge, and a cooldown for each of the three.

## Jumping during a charged push (approved by the user 2026-12-24)

- Jump works in the middle of the charge and the charge goes on: same speed, distance, damage and cooldown. It can still hit.
- A normal jump's height. One made in a charge that began on the ground leaves the double jump.
- Hitting someone stops you at them and cancels the rest of the jump. A miss keeps it, with the usual exit speed.
- A charge that already climbs faster than a jump gains nothing until it ends.
- Low cover no longer ends the charge once you have jumped: the level itself blocks you, until you are over it.

Approaches: **the charge goes on (picked)**, so it can climb and cross cover but can pass over an enemy; or the jump ends the
charge and throws you on, which is an escape but gives up the hit.

How: both machines keep the jump's own upward speed at the moment each push of the charge is applied, so a jump is not lost in the
same frame or to pushes still on their way to a joined player.

## Approaches for the look rule

1. **Split at 20 degrees below level (proposed).** Every right click does something. You must look clearly down to slam.
2. **Split at level.** Simplest, but a slight downward look at a nearby enemy would slam by mistake.
3. **Up and down zones with a dead zone between.** Hardest to trigger by mistake, but right click often does nothing.

## Not in this version

A block, an ultimate, or changes to the V punch.

## Left to the builder

- The server decides hits and launches, as the Greatsword does. Check your own movement at 100 ms of lag as a joined player.
- Rules and numbers go in their own header with unit tests: the look split, charge, fall scaling and wall hit.
- The weapon goes on the end of the weapon list, after the Freeze Ray, and needs a loadout card, hit words and a checklist entry.
