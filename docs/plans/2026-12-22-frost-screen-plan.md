# Frost Screen Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A chilled player's own screen frosts at the edges, driven by their Chill.

**Architecture:** Pure rules in `FPressureChillRules` decide how far the frost reaches and whether it drifts. A scripted
post-process material `M_FrostScreen` draws it from two parameters. The character puts a dynamic instance of it on its own
first-person camera (locally controlled only) and drives it each tick.

**Tech Stack:** UE 5.9 C++, editor Python (material script), UE automation tests.

**Spec:** `docs/plans/2026-12-22-frost-screen-design.md`

## Global Constraints

- Full Chill: frost reaches `MaxFrostReach = 0.17` of the screen from each edge (UV units, about a third of the way to the centre).
- Only your own view: shown iff locally controlled and Chill > 0.
- Reduce motion: drift parameter 0, no breathing.
- Blendable weight 0 when no frost. No commit until the user says.
- Build: `scratchpad\build-pressure.bat`; tests: `scratchpad\run-tests.bat <log>`; count result lines only.

## Review Focus

1. A material that fails to compile shows nothing while every C++ test passes: check the material asset test and the screenshots.
2. Wide (1680×720) and tall (1280×800) screens: the frame hugs every edge, corners included.
3. Lag: Chill steps of 2.5 must not make the frost edge jump (client smoothing).
4. Death mid-Chill: frost gone at once.
5. Third-person camera: the frost carries through `CalcCamera` (checked with a third-person shot).

---

### Task 1: Frost rules

**Files:** Modify `Combat/PressureChill.h`, `Tests/PressureChillTest.cpp`

**Interfaces — Produces:**
- `static constexpr float MaxFrostReach = 0.17f;`
- `static float FrostReach(float Chill)` = `MaxFrostReach * BarFraction(Chill)`
- `static float FrostDrift(bool bReduceMotion)` = 0 or 1
- `static bool FrostOnScreen(bool bOwnView, float Chill)`
- `static float FrostShown(float Shown, float Target, float DeltaSeconds)`: eases toward Target, snaps to 0 when Target is 0.
- Removes `FrostEdge`.

- [ ] Step 1: Replace the `FrostEdge` asserts with a `Pressure.Chill.FrostScreen` test: reach 0 at 0 Chill, half at 50, `MaxFrostReach` at 100 and 140; `MaxFrostReach < 0.25` (centre clear); drift 1/0; on screen only with own view and Chill > 0; `FrostShown` moves partway in one 1/60 s frame, gets within 0.001 in 1 s, and is 0 at once when the target is 0.
- [ ] Step 2: Build. Expected: compile errors (rules missing) = red.
- [ ] Step 3: Implement the rules.
- [ ] Step 4: Build and run `Pressure.Chill`. Expected: pass.

### Task 2: The frost material

**Files:** Create `Scripts/make_frost_screen_material.py`; Test `Tests/PressureChillTest.cpp`

**Interfaces — Produces:** `/Game/Pressure/Effects/M_FrostScreen` with scalar parameters `Reach` (0..0.17) and `Drift` (0/1);
post-process domain, after tonemapping.

- [ ] Step 1: Test `Pressure.Chill.FrostMaterial`: loads, `MaterialDomain == MD_PostProcess`, has scalar parameters `Reach` and `Drift`.
- [ ] Step 2: Run it. Expected: fail (asset missing).
- [ ] Step 3: Write the script: edge distance from viewport UV, a Voronoi noise threshold scaled by Reach for the crystal edge,
  PostProcessInput0 sampled warped and blurred in a few taps, tinted pale blue toward the edge; Drift gates time. Run it as a commandlet.
- [ ] Step 4: Run the test. Expected: pass; the commandlet log has no errors for M_FrostScreen.

### Task 3: Your own camera, the HUD bands out, and the harness

**Files:** Modify `PressureCharacter.h/.cpp`, `PressureHUD.h/.cpp`, `Weapons/PressureWeaponShots.cpp`

- [ ] Step 1: `UpdateFrostScreen(float DeltaSeconds)` in the locally controlled tick block: make the MID on first use, add it to
  `FirstPersonCameraComponent->PostProcessSettings`, set `Reach` from `FrostShown(…, FrostReach(Chill))` and `Drift`, weight 1 when it is above 0, else 0.
- [ ] Step 2: Remove `DrawFrostEdge` (its call, declaration and body).
- [ ] Step 3: Harness mode 6: chill self to 50 and shoot `frost_half`, to 100 and shoot `frost_full`, third person and shoot `frost_third`, wait out the drain and shoot `frost_gone`.
- [ ] Step 4: Build, full suite. Expected: all pass.
- [ ] Step 5: Run mode 6 at 1280×720, 1280×800 and 1680×720; open the shots: frost at the edges and corners, a clear centre, none in `frost_gone`; the log has no material errors.
