# Building Pressure: speed, storage and code quality

Read this before changing anything under `Pressure/`.

## The frame budget

Quinn wants 240 fps. That leaves **4.2 ms** for each of the game thread, the render thread and the GPU.

**Measured, not guessed.** Every speed change starts and ends with a measurement, and stays only if the number moved. The 2026-12-19 audit expected ray tracing, virtual shadow maps and the HUD to be the problem. Switching the first two off made the game slower, the HUD cost almost nothing, and the real cost was the arena mirror.

1. Run `Pressure/Scripts/measure_frame.py` (its docstring has the command line) with one case per idea. It compares the cases inside one run, twice each, always from the same spawn point. The packaged game picks one of four at random, so run it several times.
2. Read the result with `python Pressure/Scripts/read_csv_profile.py`.
3. Trust a difference only when both rows of a case agree and the gap is larger than the gap between the two `base` rows. Close other programs that use the graphics card.
4. Put the before and after numbers, the resolution and the graphics card in the commit message.

Editor builds add about 4 ms to the game thread. Use them to compare cases, and quote player-facing fps from a packaged build only (`read_csv_profile.py` has the command line).

### Baseline

Test arena spawn point, standing still, RTX 3060 and Ryzen 5 7600X, 1920x1080. Replace these rows when you measure again.

| Packaged Development build, 2026-12-19 | Frame | Game thread | GPU | fps |
|---|---|---|---|---|
| Epic, 100% render resolution (second pass, five runs) | 17.9 ms | 2.0 ms | 14.5 ms | 56 |
| Epic, 67% (first pass) | 19.4 ms | 2.1 ms | 14.4 ms | 52 |
| Medium, 67% (first pass) | 10.6 ms | 2.1 ms | 7.8 ms | 95 |
| Low, 50% (first pass) | 6.2 ms | 1.8 ms | 4.2 ms | 161 |

A browser was also using the graphics card in the first pass, so a quiet machine should do a little better. The game thread already fits 240 fps; the graphics card decides the rest. No fight, second player or packaged Shipping build has been measured yet.

### What costs the most here

- **Anything that draws the scene again**: planar reflections, scene captures, the minimap camera. Each one costs a whole extra view, even when its surface is off screen. Draw it only while the local player can see it.
- **Render resolution**, then shadows and lights, then Lumen. A new shadow-casting light needs a reason.
- **Per-frame code**: an actor or component ticks only while it has something to animate. Turn its tick off when it goes idle, or use a timer.
- **Searching the world**: `TActorIterator` belongs in BeginPlay or an event. When several systems need the same actors in a frame, gather them once, as `APressureHUD::GatherFrameActors` does.
- **Loading by path**: load in the constructor or BeginPlay and keep the pointer in a `UPROPERTY`. `UPressurePreloadSubsystem` keeps the sound, effect, weapon, animation and UI folders in memory; add a new folder to its list if a fight loads from it.
- **The network**: replicate events and state that clients cannot work out. Cosmetic effects run locally from that state.

## Storage

Art lives in Git LFS, and every version of a changed file is kept for good. Saving a 20 MB file five times costs 100 MB.

- **Commit what the game or a build script loads**, plus the final `.blend` or source image it came from. Keep work-in-progress renders, turntables and contact sheets on your own disk.
- **Screenshots for `production/qa/evidence/` are JPG**, at most 1920 wide and about 250 KB, and only the ones that prove something. A 1080p PNG is ten times that size.
- **Textures** are as large as they appear on screen. UI art goes in at its 4K display size, masks and gradients at 512 or less.
- **Binary assets go in once, finished.** Batch art changes into one commit.
- When you replace an asset, delete the old one and its source in the same commit, after checking that nothing names it. Search `Content/` (binary search), `Source/`, `Scripts/` and `Config/`: much of this project loads assets by path, so the editor's reference viewer misses those uses.
- New folders loaded by path need a `DirectoriesToAlwaysCook` line in `Config/DefaultGame.ini`. Without it they work in the editor and are missing from the packaged game.

## Code quality

- **Rules live in plain structs** with static functions and no world access (`FPressureGauge`, `FPressureLoadoutRules`), each with a test in `Source/Pressure/Tests/`. Components and actors call them.
- A new system gets its own file pair. The arsenal is split across `PressureArsenal*.cpp` (input, tick, firing, effects, one file per larger weapon), so put new weapon behaviour beside them.
- The server decides damage, pressure and hits. Clients predict only their own movement and effects.
- Every effect respects **Reduce motion** (`UPressureGameUserSettings::bReduceMotion`).
- HUD drawing scales through `S()`, and is checked at 16:10, 16:9 and 21:9.
- Plugins and modules stay only while something uses them. Each one slows compiling and grows the download: the engine's path tracer denoiser, on by default, added 133 MB to the packaged game until it was switched off.

## Done means

`powershell -File Pressure/Scripts/check.ps1` does the first two.

1. `PressureEditor Win64 Development` builds with no errors or new warnings.
2. Every `Pressure` automation test passes. Run headless with `-nullrhi` and `"-ExecCmds=Automation RunTests Pressure;Quit"`, then count `Result={Success}` and `Result={Fail` in the log: the exit code alone can hide a failure.
3. Anything visible has been looked at in a screenshot of the running game.
4. Anything that runs every frame, draws, or replicates has before and after numbers.
5. The commit message says what was not tested. Two-player behaviour is the usual gap.
6. A change to a weapon also updates its items in `docs/plans/weapon-checklist.md`. Only Quinn ticks its boxes.
