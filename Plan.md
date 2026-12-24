# Pressure: final-product idea (detailed, 18 Dec 2026)

This builds on the 18 Dec Design Bible update. Where the two differ, this note is newer. Every number is a baseline to tune in playtests. Numbers marked *(proposed)* were added in this write-up and weren't discussed, so check them.

## 1. The pitch
- A PC-only gothic-horror arena shooter. Lacquered marionettes perform deadly "roles" for a secret Victorian order.
- Core fantasy: build a combo from D to S with varied weapons and movement, then cast a route-specific ultimate that finishes a rival pushed past the red line.
- Modes at 1.0: 6-player FFA (main), 3v3 kill race, 1v1 duels, custom lobbies and timed trials.
- Business: a one-time purchase. Nothing is sold in-game, progression is cosmetic only, and seasons, weapons and maps are free.
- Pillars, in priority order: (1) combo routes that reward variety, (2) readable threats at speed, (3) gothic horror mood that never hurts readability.

## 2. Story: The Method
### Premise
- In a fog-bound Victorian city, a secret order called the Unlit Footlights found that a role performed perfectly lets *something real* step into the performer.
- Humans who tried lost themselves to their roles, so the order carves lacquered understudies to perform for them.
- Matches are performances. Each of the 320 routes is a written role: opener = theme, parent = act, cast group = how it ends.
- S is the moment the role takes hold, and the ultimate is what the role does through you.
### The four rival orders (lore only; players never pick one)
- **Unlit Footlights** (Light): want every role performed at least once.
- **Prompters' Guild** (Intermediate): believe the roles only work if performed in one exact order.
- **Bellwrights** (Advanced): want one perfect performance, then every other role burned.
- **The Severed** (Shoto/Grapple): believe the roles are a cage, and cut themselves free.
- Each order writes notes in the margins of the codex pages. Their notes contradict each other, so players piece together the truth themselves.
### Clues seen in play
- **The S-face**: at S your blank mask presses out a stranger's face for ~1 s, like wax pushed from behind. Each route has its own face, and none belong to any marionette.
- **The empty house**: the crowd reacts to play although the theatre is empty (see Audio).
- **Possession**: repeating the same route back to back gives slightly less meter, and your S-face lingers longer so opponents can read the habit.
### Hook and delivery
- The central mystery: 320 performed roles make up a cast list. For what play, and for whose audience? The final season answers it.
- Story comes through codex pages earned by landing routes, plus an optional, skippable 60–90 s prologue cinematic (the order carving an understudy, leading into the tutorial).
- Seasons last ~6 months, and each adds one codex chapter. No other cutscenes.

## 3. World, art and props
### Look
- Victorian Gothic church metalwork (pointed arches, trefoils, rose windows, worn gold inlay) over riveted blackened steel, oxblood leather and vermilion ember seams.
- The reactor and industrial machinery are scenery, not the story.
- Palette unchanged: Ground #1f1112, Panel #2b1819, Ivory #f1e7d8, Brass #d6a24c.
- Group colours: Light #c8903a, Intermediate #6e8fd6, Advanced #e0583a, Shoto/Grapple #22a596. They are reserved for weapons only and always come with labels.
### Fighters
- Lacquered marionettes with brass joints and blank masks. No visible strings.
- Lacquer damage in three stages, readable at 10 m: hairline cracks at 25%, split lacquer at 50%, glowing ember seams past the ~75% finish line.
- At rank A and above: a whole-body glow and ember trails. At most two visible effect layers per player.
### Props
- Props are oversized, crooked, handmade and slightly wrong in scale, in the spirit of Little Nightmares.
- Hanging props are mostly visible fly-rigging (battens, counterweights, sandbags, painted flats on chains). Truly floating props are rare and only appear in story spots.
- Hanging props swing when grabbed, landed on or shot, then settle.
- Shoot-to-drop is rare: a few telegraphed spots per map.
- Rose windows tint each area toward a group colour, which also helps navigation.
- Painted theatre flats mark the edge of the world.
- A follow-spot tracks the top-scoring player and turns vermilion when they reach S.

## 4. Core rules
### Pressure (reverse health)
- Pressure fills from 0% to 100%. At 100% you're eliminated, and the kill goes to whoever lands the final point.
- A hidden red finish line sits at ~75%. The ultimate deals 25%, so it finishes anyone past the line.
- Low-rank kills are possible but rare: rank damage is tuned so normal hits only finish victims already near 100%.
- Full drain out of combat: it starts after a short delay (*proposed* 4 s without dealing or taking damage) and drains fast (*proposed* 10%/s). **Risk:** a victim at 70% can escape and fully reset, which undercuts the red-line loop. Watch this first in playtests.
### Combo meter
- 350 points in total, with rank bars of C 50, B 80 and A 120.
- Base points by group: Light ×1, Intermediate ×2, Advanced ×6. Add +0.5 each for moving, an airborne target, 20 m+ range and a weapon switch, capped at ×3. A lit weapon gives ×1.5. Repeating a weapon within a rank decays toward ×0.5.
- Hit-count guarantees: B by hit 6, A by hit 11 (10 with an Advanced opener), and S by hit 15, 16 or 17 (Advanced, Intermediate, Light).
- The timer is 4.5 s. When it runs out you drop one rank, landing halfway along the lower bar.
- Falling below A loses your parent; falling to D keeps only the theme. An unused S drops to A and keeps its parent. Casting S resets you to D.
- Combos carry across targets: your meter is yours, whoever you hit.
- Getting hit doesn't affect your combo. A perfect parry steals combo time from the attacker and adds it to yours.
- Switching weapons cancels an attack's recovery; each weapon keeps its own cooldown. Inputs buffer for ~0.1 s.
### Ultimates
- Four styles, set by the group you hold when you cast: Lunge (Light), Projectile (Intermediate), Charged Beam (Advanced) and Grab (Shoto/Grapple).
- All four are unparryable, deal 25%, charge for at least their minimum window and fire automatically at 1.0 s.
- Every style can hit several enemies in its path.
- Grab is only available if Shoto or Grapple was used before reaching A.
### Rewards
- Light: Bloodrush + 15% heal. Intermediate: Armour Protection + 15% heal. Advanced: Mark + 15% heal. Shoto/Grapple: 25% heal and no buff.
- A mostly-melee combo adds +10% heal, capped at 35% per S.
- Buffs last 25 s, don't stack and are replaced by a new S kill. A perfect parry strips the target's buff.
- A missed ult gives no buff, but keeps you at S for 5 s.
### Match rules
- FFA: first to 30 kills, ~15-minute target, 25-minute hard cap.
- At the cap, the most kills wins; ties are broken by most S casts.
- Assists: anyone who hit the victim within ~5 s gets an assist and a little meter (*proposed* 10 points).
- Respawn: 4 s in total, including a 2–3 s kill-cam. You spawn near the action but safe from it, with ~2 s of protection that ends early if you attack.
- Advanced weapon: one fixed spawn per map, with no announcement. It respawns 90 s after pickup and drops on death; it's yours permanently after 10 ult kills.
- Leavers are replaced at once by a bot at their score, until a player joins in progress.
- Parties: FFA allows duos at most, with reports for teaming. 3v3 takes parties of up to 3.

## 5. Weapons and loadout
- Seven active slots plus two tools that are always carried.
- Slots 1–4 (Light): any 4 of the 7. Assault Rifle, Shotgun, Throwing Knives, Kusarigama, Flame Arm, Lightning Gun, Trick Cleaver.
- Slots 5–6 (Intermediate): a draft of 2 from 5 random, done in 15 s during the load. They unlock at your first S. Hand Cannon, Super Shotgun, Nailgun, Rocket Arm, Axe, Coin, Grenade Launcher, Stake Gun, Freeze Ray (2026-12-21: a held beam that chills and ices the floor; docs/plans/2026-12-21-freeze-ray-design.md).
- Slot 7 (Advanced): from the map pickup, or permanent after 10 ult kills. Railcannon, Greatsword, Reactor Orb.
- Always carried: Shoto (V; parry, bat, coin split, post-parry cut) and Grapple (Q; 15 m tether, belt bounce).
- Unlocks: you start with four easy Lights (Assault Rifle, Shotgun, Throwing Knives, Lightning Gun). The rest unlock by level over 5–10 hours. Advanced weapons are available as pickups from the first match.
- Balance target: Intermediate pick rates and per-minute contributions within ±10% of each other.
### Season-one 4th Advanced (choose one later)
- **Bellhammer**: a slam that rings out a shockwave, launches enemies and leaves a short slow zone.
- **Pendulum**: a chained counterweight that anchors to a surface and swings as a hazard; you can also grapple it.
- **Lantern of Vigil**: a thrown lantern that lights a 6 m circle, revealing and slowing enemies inside.

## 6. Modes
- **FFA (6 players)**: the main mode, with the rules above.
- **3v3 kill race**: a shared team kill target (*proposed* 40) with the same 25-minute cap. Hitting a teammate's combo target adds a little meter to that teammate. Allies have an ivory outline and nameplate; group colours are never used for teams.
- **1v1 duels**: the same rules on smaller sections of the maps (*proposed*).
- **Custom lobbies**: adjustable kill target, weapon pools and timers.
- **Timed trials**: reach S under par times (bronze, silver, gold), route challenges, ult-dodge drills and movement courses on each map's real routes.
- No ranked at launch; hidden skill-based matchmaking only.

## 7. Maps
### Principles (taken from CS2, Overwatch and Splitgate)
- Loops with no dead ends: every room has at least two exits.
- Named landmarks you can recognise in under a second, with matching callouts.
- High ground must be earned, and every strong position has a flank route.
- Every range on every map: a long spine, mid-size rooms and close pockets. Sightlines stay under 60 m (the Charged Beam's range).
- Authored movement lines: wall-run walls feed slide ramps, which feed grapple points. Runnable walls have worn gold trim.
- One signature mechanic per map.
- Medium size, with spawns placed near the action but safe from it, to keep the 5–10 s find-a-fight target.
- Layout: mainly one floor, with quarter floors on the sides and middle, and short sunken dips (no full under-stage layer). Trapdoors and stage lifts launch players onto the quarter floors.
- Fog only beyond 40 m. Fighters are always rim-lit against dark backgrounds.
### The three maps
- **Unstrung Nave**, the order's chapel. A long nave spine for long-range weapons, pillared side aisles for close flanks, and a prompt-box dip under the altar that closes the loop. *Signature:* the organ loft quarter floor, with the Advanced spawn nearby.
- **Tidewake**, a flooded river music hall. *Signature:* every ~3 minutes the tide turns, after a bell warning and a Stage Manager cue. High water seals the orchestra pit and low routes; low water opens them.
- **Puppetmaker's Hill**, the carvers' workshop estate: lathe rooms, lacquer vats, racks of unfinished bodies. Also hosts the tutorial. *Signature:* a revolving stage in the centre that turns every couple of minutes, swinging cover and sightlines around.

## 8. Movement and effects
- The existing set stays and gets polished: walk 3.25, wall run 4.5, dash 7.5, air cap 9, grapple 9.8 and slide 10 m/s, plus double jump, mantle and wall bounce.
- **Monkey bars (battens)**: momentum swings. Carry speed in and release at the right moment for a long launch.
- **Wall run**: in first person your hand drags along the wall. Scrape sounds vary by surface (stone, wood, brass, wet), and a temporary gold paint line marks the path you took.
- **Grapple**: a taut brass chain that snaps straight on hit and sags on release. In first person, the wrist launcher kicks back on fire.
- **Double jump**: a sharp burst of steam vented from the back joints (replaces the current air puff).
- **Wall bounce**: a puff of plaster and lacquer dust where your feet push off, plus a brief crack decal.
- Later: rope swings on fly-loft lines, and trapdoor launches as dedicated movement.

## 9. Animation
### Pipeline
- Hand-keyed in Blender, with Control Rig adding procedural joint life in engine.
- Motion Matching for locomotion, and Chaos fracture for deaths.
### Body
- Fluid in motion, uncanny at rest: after ~1.5 s idle, the body goes dead still with occasional joint twitches, and the stillness breaks the moment it moves.
- Every movement has its own silhouette at 10 m: a flat, low slide; a wall run with one hand dragging sparks; a grapple with the arm locked straight; a dash with a forward lean.
- Unique third-person attack animations for all 20 weapons.
### First person
- Weighty and mechanical: strong recoil and settle, visible brass mechanisms on reloads and transforms, lacquered hands with gaps at the joints.
- Keep the current grips and holds; rebuild the weapon sets that are weak. (The synced first/third-person pose idea stays scrapped.)
- Mechanical weapon swaps in 0.15–0.25 s. Every weapon gets an inspect that shows off its focal highlight.
### Combat reactions
- Hit reaction: the upper body rocks away from the impact while the legs stay untouched. The rock scales gently with the victim's Pressure and is capped so it never distracts.
- The struck joint is knocked out of true for ~0.5 s, then Control Rig clicks it back.
- Melee hitstop: 2–3 frames, on the attacker's side only.
- Aim punch: a light view kick from Advanced hits and ults only.
- Ult wind-ups each have a locked silhouette plus the S-face: Lunge a low coiled crouch, Projectile an arm raised with the weapon venting, Beam a braced and level stance, Grab the chain arm drawn back.
- Perfect parry: a fast diagonal Shoto guard with a white spark ring and a brief freeze on both bodies.
- Death: the lacquer shell shatters and the brass frame folds to the floor. Large shards fade in ~3 s; small flat shards stay on the floor for the match.
- Spawn protection: a wet-lacquer sheen that dries as protection runs out, and dries at once when you attack.
### Buff auras (big and visible, within the two-layer rule)
- **Bloodrush**: vermilion afterimages of your whole body at speed.
- **Armour Protection**: brass plates orbit your torso and flash and clink when they absorb a hit.
- **Mark**: a narrow follow-spot cone from above on the marked target, visible across the map.

## 10. Audio
### Combat
- **The victim is the instrument**: hits are true foley, and the target's body changes voice with its Pressure: a hollow wood knock, then a dry crack, then a cracked bell past the finish line. You can hear who is finishable.
- **Tunnel hearing**: each rank strips a layer of world sound until, at S, almost only your target and the priority cues remain. The ult brings everything back at once.
- **Ult charges**: mechanical only (steam, clockwork, ratchets), distinct for each style and rising through the charge window.
- **Parry**: a sword ring that grows longer and cleaner with each perfect parry in a chain (replaces the major-scale chime).
- **Kill**: a deep lacquer shatter, then the stripped world sound rushes back. The victim hears the shatter, then silence before the kill-cam.
- **Weapons**: period-mechanical (black powder, brass actions, chain, steam) with cinematic punch layered on top.
### World
- **The house as radar**: empty seats murmur from the direction of the highest-stakes fight (someone at S or past the finish line). The house goes dead silent while any ult charges nearby.
- **Bodies**: brass joints creak on movement, quietly and briefly, giving footstep-level information without distracting enemies.
- Every movement is audible; walking is quiet but not silent.
- HRTF spatial audio for headphones.
### Music and voices
- Diegetic sources (organ, gramophones, a faltering pit band) make up most of the soundscape. The non-diegetic score plays only at key moments: S, POTG and the final kill.
- Inner thoughts at low rank give way to the role's whispering voice from A, used sparingly and always subtitled.
- A cold Stage Manager voice is used rarely: the intro lineup, set-piece warnings, the POTG intro and the final kill.
### Mix priority (never masked)
- Ult charge sounds, the steam whistle for an imminent elimination, enemy movement within ~20 m, and the parry cue.

## 11. Match flow
1. **Load (15 s)**: the Intermediate draft, picking 2 of 5, with random picks on timeout.
2. **Lineup (~4 s)**: all six understudies hang still on the store-room rack under one gaslight. The Stage Manager reads each name and role, and each mask lights up as it's read.
3. **Holding room (~3–5 s)**: first person in a sealed wing behind an iron gate. You can move and look.
4. **Waking**: the gate lifts, your mask's eyeholes fill with light, the role whispers its first line, and play begins.
5. **Play**: kills, 4 s respawns with kill-cams, and the map's set pieces.
6. **Final kill**: a Stage Manager line, then Play of the Game.
7. **Play of the Game**: the strongest moment across categories (route, clutch, parry chain, long-range ult), introduced by the Stage Manager.
8. **End slide 1, everyone**: kills, deaths, S casts, ult hit %, favourite route and total Pressure dealt.
9. **End slide 2, you**: mastery bars, new codex pages, routes unlocked, personal bests (fastest S, longest parry chain, buffs stripped) and rewards. Report and mute options are here.

## 12. HUD and prompts
- Style: thin engraved brass frames, ivory serif numerals and stained-glass emblems.
- Layout: your Pressure gauge bottom-left; the combo meter middle-right with the kill feed just below it; quiet area callouts in a corner; the weapon slot bar with lit slots glowing.
- Kill feed entries show the killer, the cast-group emblem and the victim, fading after ~5 s.
- No minimap. The scoreboard map shows the layout and your own position only.
- Threat signals: the crosshair changes shape when the target can be finished, plus the steam whistle and an edge-of-screen marker for imminent eliminations.
- Prompts: a parry mark near the crosshair, interact icons with their keys, and an ult-ready signal showing your current cast style. All of them shrink to icons as you learn them, with a setting to keep them full size.
- Reaching S is never announced on the HUD; others learn it nearby from the S-face, the glow and the house's murmur.
- Comms: a ping wheel, plus voice chat for parties and 3v3 (off by default in FFA).
- Readability target: new players read the signals correctly 80% of the time at 10 m.

## 13. Front end, hub and practice
- **Title screen**: a blank mask on black velvet under one gaslight slowly turns to face you, and the logo fades in.
- **Hub**: a walkable order house, solo by default, which friends can be invited into to walk around and interact while waiting.
  - The store room holds loadout and cosmetics, with your understudy on the rack.
  - The library holds the codex: a bound prompt book plus a rose window that fills pane by pane.
  - The rehearsal hall holds training, the combo lab and trials.
  - A noticeboard by the door carries patch notes and season posters.
- **Tutorial**: your understudy being carved and tested in the Puppetmaker's Hill workshop, with slow motion that fades as it "wakes". You earn your first codex page at the end. There's also a plain training room and the optional prologue.
- **Combo lab (Tekken-style)**:
  - Pick any of the 320 routes and follow its step checklist (movement, opener, parent, cast); steps tick off as you land them.
  - A live log shows switches, movement bonuses and meter per hit.
  - A ghost demo performs the route first.
  - Dummy movement and attacks can be recorded and replayed to practise parries and dodges.
- **Dummies**: movement presets (stand, strafe, jump, wall run, grapple), a settable Pressure level, fighting back with parryable shots and telegraphed ults, and an airborne lock.

## 14. Progression and cosmetics
- **Codex**: book plus rose window, one page per route, with marginalia from the four orders.
- **Mastery** per weapon: earns weapon finishes (metal, lacquer and glass variants, with silhouette and highlight unchanged) and finisher flourishes (kill poses, shatter colours).
- **Cosmetic slots**: mask carvings, lacquer finish (kept clear of group colours), shatter colour, weapon charm and weapon finish.
- **Achievements**: story chapters, route collections, trials and skill feats (e.g. a 5-step perfect parry chain, or an ult kill while you're past the red line yourself).
- Nothing is for sale. Every cosmetic is earned.

## 15. Tech, platform and release
- **Platform**: PC, keyboard and mouse only.
- **Day-one options**: FOV (80–120), raw input, per-scope sensitivity, full key rebinding, uncapped frame rate and a low-latency mode.
- **Performance**: 144 fps at 1080p on a mid-range GPU (around an RTX 3060), plus a lean competitive preset aimed at 240 fps.
- **Networking**: listen servers for playtests, dedicated servers at launch. Server-side validation of hits and movement.
- **Accessibility**: colour-blind presets with labels, captions for every audio cue, motion-comfort options (shake, FOV kick, flashes), and a trial-only timer assist.
- **Telemetry**: local match logs with opt-in upload through the launcher, feeding a simple metrics dashboard.
- **Saves**: progress saved locally, with a one-time migration to Steam.
- **Localisation**: English first, with all text in string tables from day one.
- **Distribution**: a small themed launcher on the Pressure GitHub for playtests. Steam is the very last step: Early Access, then 1.0.
- **Seasons**: ~6 months each, bringing a codex chapter, the 4th Advanced in season one, and new mastery cosmetics.

## 16. Playtest metrics
- Time from opening hit to S (~15–20 s average, 8–10 s skilled), and victim Pressure when the ult is cast (target ~75%).
- Ult hit rate (target ~85%), split by style and skill.
- Buff uptime under 50%, with ~25% of buffs stripped by parries.
- Intermediate pick rates and contributions within ±10%.
- Kill cycle ~60 s, and match length ~15 minutes.
- New for this plan: how often victims fully drain after escaping, how often low-rank kills happen, and how many ults hit more than one target.

## 17. Build order (with done-when checks)
1. **Core rules**: swap health for the 0–100% gauge, move to 6-player FFA, rebuild the meter and rank drops, model routes, add the four ult styles and the buffs. Remove stagger, HEAT/RESERVE, SS ranks and the S words. *Done when:* the headless Pressure test suite passes with new tests for every guarantee and drop case, and a bot-free 2-player session reaches S and kills.
2. **Weapons and loadout**: check all 20 weapons against the spec, add the slot rules and draft, Advanced pickups and permanence, and all 20 third-person attacks. *Done when:* every weapon's numbers match a spec test, and the draft works during the load.
3. **Maps**: greybox all three against the principles, then their signature mechanics, then props. *Done when:* each map passes a 6-player walkthrough with no dead ends, sightlines under 60 m, and a working signature.
4. **Feel pass**: animation (stillness, hit reactions, ult silhouettes, shatter), movement effects, and the audio systems (victim-as-instrument, tunnel hearing, house radar).
5. **Readability**: ult telegraphs, HUD layout, prompts, kill feed, POTG and end screens, then run the 10 m readability test. *Done when:* testers hit 80% correct reads at 10 m.
6. **Front end**: title screen, hub with friend invites, codex, combo lab, trials, dummies and tutorial.
7. **Playtests**: the GitHub launcher, match logs and dashboard. Then 3v3, duels, custom lobbies and bots (slow combos, telegraphed attacks, restrained movement).
8. **Launch prep**: dedicated servers, accessibility pass, prologue cinematic and achievements. Steam Early Access is the very last step.

## 18. Parked (not scheduled)
- The full Victorian theatre arena (~100 × 120 m, three levels).
- Drop-in spawning from above.
- Mid-match scene changes beyond each map's single signature.
- Theme buffs as a second buff layer.

## 19. Open questions
- Which of the three 4th Advanced concepts goes into season one?
- The full-drain delay and rate, once playtests show how often victims escape and reset.
- The 3v3 team kill target, and duel map sections.
- How much meter an assist gives.
