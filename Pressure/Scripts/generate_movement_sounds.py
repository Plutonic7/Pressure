"""
Synthesizes simple placeholder movement sounds (no audio assets needed) and imports them into
/Game/Pressure/Audio with the names APressureCharacter loads:

  S_Jump, S_Land, S_SlideLoop (looping), S_Dash, S_WallRun, S_Mantle, S_GrappleFire, S_GrappleRelease,
  S_WallRunLoop (looping), S_JumpVoice (the "huh" on a jump), S_BarGrab, S_Incoming (the HUD's parry warning)

Replace any of them with real recordings later by importing a sound with the same name.

Run with the editor closed:
  UnrealEditor-Cmd.exe Pressure.uproject -run=pythonscript -script=<this file> -unattended -nullrhi
To (re)import only some of them, set PRESSURE_SFX_ONLY first, e.g. PRESSURE_SFX_ONLY=S_JumpVoice,S_BarGrab
"""
import math
import os
import random
import struct
import wave

import unreal

RATE = 48000
DEST = "/Game/Pressure/Audio"
OUT_DIR = os.path.join(unreal.Paths.project_saved_dir(), "GeneratedAudio")
random.seed(7)  # same sounds every time (48 kHz since 2026-12-09: crisp, short, Deadlock-style)


def noise(n):
    return [random.uniform(-1.0, 1.0) for _ in range(n)]


def lowpass(samples, alpha_at):
    """One-pole low-pass; alpha_at(i) gives the smoothing per sample (small = darker)."""
    out, y = [], 0.0
    for i, s in enumerate(samples):
        y += alpha_at(i) * (s - y)
        out.append(y)
    return out


def envelope(n, attack, release, curve=2.0):
    """Linear attack then a curved release, both in samples."""
    env = []
    for i in range(n):
        a = min(1.0, i / max(1, attack))
        r = min(1.0, (n - i) / max(1, release)) ** curve
        env.append(a * r)
    return env


def sine_sweep(n, f0, f1, decay):
    out, phase = [], 0.0
    for i in range(n):
        t = i / n
        f = f0 + (f1 - f0) * t
        phase += 2 * math.pi * f / RATE
        out.append(math.sin(phase) * math.exp(-decay * t))
    return out


def mix(*tracks):
    n = max(len(t) for t in tracks)
    return [sum(t[i] if i < len(t) else 0.0 for t in tracks) for i in range(n)]


def scale(samples, gain):
    return [s * gain for s in samples]


def normalize(samples, peak=0.8):
    m = max(1e-6, max(abs(s) for s in samples))
    return [s * peak / m for s in samples]


def seconds(s):
    return int(RATE * s)


def highpass(samples, alpha):
    """Removes the low end: the signal minus its one-pole low-pass. Keeps transients crisp."""
    low = lowpass(samples, lambda i: alpha)
    return [s - l for s, l in zip(samples, low)]


def click(n, brightness=0.6, length=0.004):
    """A short, bright transient (a few ms) that gives each sound a precise start."""
    # envelope() releases from the *end* of its buffer, so build the burst at its own short length
    # (it decays over the whole burst) and pad it with silence up to n.
    m = min(n, max(2, seconds(length)))
    burst = [a * e for a, e in zip(highpass(noise(m), 1.0 - brightness), envelope(m, 1, m, 3.0))]
    return burst + [0.0] * (n - m)


def seamless_loop(src, n, fade):
    """Crossfades the extra tail of src (length n + fade) into its head so it loops without a seam."""
    loop = src[:n]
    for i in range(fade):
        w = i / fade
        loop[i] = loop[i] * w + src[n + i] * (1 - w)
    return loop


def piano(f, length):
    """One struck string: harmonics (slightly sharp, the high ones dying first) after a soft hammer knock."""
    n = seconds(length)
    partials = []
    for k, gain in enumerate((1.0, 0.5, 0.28, 0.16, 0.08, 0.05), start=1):
        fk = f * k * math.sqrt(1 + 0.0004 * k * k)
        partials.append(scale(sine_sweep(n, fk, fk, 3.0 + 1.5 * k), gain))
    tone = [a * e for a, e in zip(mix(*partials), envelope(n, seconds(0.003), seconds(0.03), 1.0))]
    return mix(tone, scale(click(n, 0.3, 0.006), 0.25))


def make_sounds():
    # Deadlock-style: every sound is short, starts on a sharp transient and has one clear tonal
    # identity, with almost no tail, so movement reads clearly without masking combat audio.
    sounds = {}

    # Jump: a tight air puff with a small rising pop.
    n = seconds(0.09)
    puff = [a * e for a, e in zip(lowpass(highpass(noise(n), 0.08), lambda i: 0.35), envelope(n, seconds(0.003), seconds(0.07)))]
    sounds["S_Jump"] = normalize(mix(scale(puff, 0.8), scale(sine_sweep(n, 260, 340, 14.0), 0.35), scale(click(n), 0.3)), 0.6)

    # Land: a short, punchy body thud with a crisp foot click.
    n = seconds(0.12)
    sounds["S_Land"] = normalize(mix(scale(sine_sweep(n, 150, 55, 14.0), 1.0), scale(click(n, 0.5, 0.006), 0.5)), 0.8)

    # Slide: a smooth, dark, quiet scrape that sits under everything (loops seamlessly).
    n, fade = seconds(1.0), seconds(0.1)
    scrape = lowpass(highpass(noise(n + fade), 0.02), lambda i: 0.08)
    sounds["S_SlideLoop"] = normalize(seamless_loop(scrape, n, fade), 0.35)

    # Dash: a fast, clean whoosh with a sharp start and a falling tone.
    n = seconds(0.16)
    whoosh = [a * e for a, e in zip(lowpass(highpass(noise(n), 0.05), lambda i: 0.6 - 0.5 * i / n), envelope(n, seconds(0.003), seconds(0.12)))]
    sounds["S_Dash"] = normalize(mix(whoosh, scale(sine_sweep(n, 900, 380, 10.0), 0.25), scale(click(n), 0.4)), 0.7)

    # Wall run start: a precise contact tick plus a short mid tone.
    n = seconds(0.12)
    sounds["S_WallRun"] = normalize(mix(click(n, 0.7, 0.005), scale(sine_sweep(n, 620, 560, 18.0), 0.4)), 0.6)

    # Mantle: a hand slap on the ledge and a short low push.
    n = seconds(0.14)
    sounds["S_Mantle"] = normalize(mix(click(n, 0.55, 0.008), scale(sine_sweep(n, 160, 100, 12.0), 0.6)), 0.7)

    # Grapple fire (2026-12-12, harder): a heavy low launch thunk, a burst of chain links rattling out, and a rising metal whine with a sharp crack on top.
    n = seconds(0.32)
    thunk = scale(sine_sweep(n, 140, 45, 16.0), 1.0)
    chain = [0.0] * n
    for k in range(9):  # links: quick bright ticks, getting closer together as the cable pays out
        at = seconds(0.02 + 0.2 * (k / 9.0) ** 0.8)
        tick = scale(click(seconds(0.03), 0.9, 0.004), 0.5 + 0.05 * (k % 3))
        for j, v in enumerate(tick):
            if at + j < n: chain[at + j] += v
    whine = [a * e for a, e in zip(sine_sweep(n, 700, 3000, 5.0), envelope(n, seconds(0.01), seconds(0.2)))]
    crack = click(n, 0.95, 0.006)
    sounds["S_GrappleFire"] = normalize(mix(thunk, scale(chain, 0.7), scale(whine, 0.22), scale(crack, 0.9)), 0.85)

    # Grapple hit: the hook bites an enemy. A fat body thud, a metal clang (inharmonic partials) and a short crunch of noise.
    n = seconds(0.38)
    body = sine_sweep(n, 110, 38, 11.0)
    clang = mix(*(scale(sine_sweep(n, f, f * 0.995, 9.0 + k), 0.4 / (1 + k)) for k, f in enumerate((880, 1370, 2110, 3330))))
    crunch = [a * e for a, e in zip(lowpass(noise(n), lambda i: 0.45), envelope(n, 1, seconds(0.12), 3.0))]
    sounds["S_GrappleHit"] = normalize(mix(scale(body, 1.1), scale(clang, 0.55), scale(crunch, 0.6), click(n, 0.9, 0.005)), 0.9)

    # Grapple release (the bounce / let go): a short rising air whump, not a chirp.
    n = seconds(0.14)
    air = [a * e for a, e in zip(lowpass(highpass(noise(n), 0.05), lambda i: 0.15 + 0.5 * i / n), envelope(n, seconds(0.02), seconds(0.09)))]
    sounds["S_GrappleRelease"] = normalize(mix(air, scale(sine_sweep(n, 220, 520, 8.0), 0.5)), 0.7)

    # Jump voice: a short breathy "huh" of effort (see make_huh).
    sounds["S_JumpVoice"] = make_huh()

    # Wall run loop: light, quick footsteps on the wall (8 per second) over a faint scrape. Exactly
    # 1 s so the steps repeat seamlessly.
    n, fade = seconds(1.0), seconds(0.1)
    grit = seamless_loop(lowpass(highpass(noise(n + fade), 0.03), lambda i: 0.12), n, fade)
    steps = [0.0] * n
    step_len = seconds(0.035)
    for k in range(8):
        start = k * n // 8
        tap = mix(click(step_len, 0.6, 0.004), scale(sine_sweep(step_len, 180, 110, 8.0), 0.6))
        for i in range(step_len):
            steps[(start + i) % n] += tap[i]
    sounds["S_WallRunLoop"] = normalize(mix(scale(grit, 0.15), steps), 0.35)

    # Monkey bar grab: a hand slap on a metal bar with a short, clean ring.
    n = seconds(0.25)
    ring = mix(*(scale(sine_sweep(n, f, f * 0.998, d), g) for f, d, g in ((520, 14.0, 0.5), (1310, 18.0, 0.3), (2150, 24.0, 0.15))))
    sounds["S_BarGrab"] = normalize(mix(click(n, 0.6, 0.006), ring), 0.7)

    # Incoming shot: a quick three-note piano riff (A5, C6, E6), high so it cuts through.
    riff = [[0.0] * seconds(0.075 * i) + piano(f, 0.12 if i < 2 else 0.28) for i, f in enumerate((880.0, 1046.5, 1318.5))]
    sounds["S_Incoming"] = normalize(mix(*riff), 0.8)
    sounds.update(make_ui_and_combo_sounds())
    sounds.update(make_combat_feedback_sounds())
    sounds.update(make_weapon_sounds())
    sounds.update(make_hit_feel_sounds())  # last: the noise before it stays the same
    return sounds


def thump(f0, f1, length, decay=12.0):
    return sine_sweep(seconds(length), f0, f1, decay)


def noise_burst(length, alpha, attack=0.005, release=0.3):
    """Low-passed (small alpha = darker) noise with a soft envelope."""
    n = seconds(length)
    return [a * e for a, e in zip(lowpass(noise(n), lambda i: alpha), envelope(n, seconds(attack), seconds(release * length), 1.5))]


def delayed(samples, delay):
    return [0.0] * seconds(delay) + samples


# Sounds that live in a subfolder of /Game/Pressure/Audio (everything else is imported flat).
SUBFOLDER = {"S_HitMarker": "Combat", "S_Kill": "Combat", "S_ComboFail": "Combat", "S_HitHeavy": "Combat", "S_Shatter": "Weapons", "S_JumpPad": "Movement", "S_GrappleHit": "Movement"}
SUBFOLDER.update({n: "Weapons" for n in ("S_Shot", "S_Blast", "S_Rail", "S_Throw", "S_Whip", "S_Flame", "S_Heavy", "S_Shing", "S_Gore")})


def make_combat_feedback_sounds():
    """
    S_HitMarker  a crisp, quiet dry tick (about 45 ms) so a stream of hits stays pleasant
    S_Kill       a warm low thump and two short mid notes rising: heavier than a hit, far lower than the perfect-parry bell
    S_ComboFail  a soft descending deflate (about 0.4 s): the combo word did not land
    S_JumpPad    a springy rising boing with a short whoosh
    """
    s = {}
    n = seconds(0.045)
    s["S_HitMarker"] = normalize(mix(click(n, 0.8, 0.002), scale(sine_sweep(n, 1900, 1500, 60.0), 0.35)), 0.22)
    kill = mix(thump(130, 55, 0.22, 10.0),
               scale(sine_sweep(seconds(0.14), 520, 520, 12.0), 0.5),
               delayed(scale(sine_sweep(seconds(0.2), 784, 784, 10.0), 0.5), 0.07))
    n = len(kill)
    s["S_Kill"] = normalize([a * e for a, e in zip(kill, envelope(n, seconds(0.003), seconds(0.08), 1.0))], 0.5)
    fail = mix(lowpass(sine_sweep(seconds(0.4), 330, 90, 2.5), lambda i: 0.35), scale(sine_sweep(seconds(0.4), 660, 180, 3.5), 0.25))
    n = len(fail)
    s["S_ComboFail"] = normalize([a * e for a, e in zip(fail, envelope(n, seconds(0.01), seconds(0.15), 1.0))], 0.4)
    pad = mix(sine_sweep(seconds(0.26), 180, 720, 4.0), scale(sine_sweep(seconds(0.26), 360, 1440, 5.0), 0.3),
              scale(highpass(noise_burst(0.2, 0.3, 0.02, 0.8), 0.3), 0.25))
    n = len(pad)
    s["S_JumpPad"] = normalize([a * e for a, e in zip(pad, envelope(n, seconds(0.005), seconds(0.1), 1.0))], 0.5)
    return s


def make_hit_feel_sounds():
    """
    S_HitHeavy  a big hit's marker: a short low knock under the tick, between S_HitMarker and S_Kill
    S_Shatter   ice breaking: a hard crack, then a scatter of high glassy pings
    """
    s = {}
    n = seconds(0.12)
    knock = mix(scale(thump(260, 95, 0.12, 9.0), 1.0), scale(sine_sweep(n, 900, 620, 22.0), 0.35), click(n, 0.8, 0.003))
    s["S_HitHeavy"] = normalize([a * e for a, e in zip(knock, envelope(len(knock), 1, seconds(0.05), 1.0))], 0.36)
    shards = [delayed(scale(sine_sweep(seconds(0.16), f, f * 0.98, 9.0), 0.4 * 0.86 ** i), 0.012 + 0.024 * i)
              for i, f in enumerate((3100, 4700, 3900, 5600, 2700, 6300, 4300, 5100, 3500))]
    ice = mix(scale(highpass(noise_burst(0.12, 0.9, 0.001, 0.95), 0.2), 1.0), scale(thump(210, 80, 0.14, 12.0), 0.7), *shards)
    s["S_Shatter"] = normalize([a * e for a, e in zip(ice, envelope(len(ice), 1, seconds(0.1), 1.0))], 0.7)
    return s


def make_weapon_sounds():
    """
    Hard, crunchy and short (Dimenshot-style): a bright crack on the first millisecond, a fat low body, almost no tail.
    S_Shot a pistol crack   S_Blast shotgun/rocket boom   S_Rail an electric zap   S_Throw a thrown-blade swish
    S_Whip a low whoosh then a sharp crack   S_Flame a short hiss   S_Heavy a huge whoosh and a thud (greatsword)
    S_Shing the Shoto leaving its sheath   S_Gore a wet crunch layered on kills
    """
    s = {}
    def shaped(x, attack, release, curve=1.5):
        return [a * e for a, e in zip(x, envelope(len(x), seconds(attack), seconds(release), curve))]
    crack = lambda length: shaped(highpass(noise(seconds(length)), 0.15), 0.0005, length * 0.9)
    s["S_Shot"] = normalize(mix(scale(crack(0.07), 0.9), scale(thump(240, 70, 0.14, 16.0), 0.9), click(seconds(0.05), 0.95, 0.002)), 0.75)
    s["S_Blast"] = normalize(mix(scale(crack(0.12), 0.8), scale(noise_burst(0.3, 0.4, 0.001, 0.95), 0.7), scale(thump(120, 36, 0.34, 6.0), 1.2)), 0.85)
    s["S_Rail"] = normalize(mix(scale(sine_sweep(seconds(0.4), 2600, 260, 5.0), 0.5), scale(crack(0.1), 0.7), scale(thump(150, 55, 0.22, 9.0), 0.9)), 0.75)
    s["S_Throw"] = normalize(shaped(highpass(noise_burst(0.16, 0.55, 0.04, 0.6), 0.06), 0.05, 0.1), 0.5)
    whoosh = shaped(lowpass(noise(seconds(0.14)), lambda i: 0.2), 0.09, 0.05)
    s["S_Whip"] = normalize(mix(scale(whoosh, 0.7), delayed(mix(scale(crack(0.06), 1.0), scale(sine_sweep(seconds(0.08), 3600, 1700, 40.0), 0.5)), 0.12)), 0.8)
    s["S_Flame"] = normalize(shaped(mix(noise_burst(0.25, 0.45, 0.02, 0.6), scale(highpass(noise_burst(0.25, 0.7, 0.02, 0.6), 0.2), 0.4)), 0.02, 0.12), 0.5)
    big = shaped(lowpass(noise(seconds(0.45)), lambda i: 0.18), 0.25, 0.15)
    s["S_Heavy"] = normalize(mix(scale(big, 0.8), delayed(mix(scale(thump(95, 32, 0.45, 5.0), 1.4), scale(crack(0.05), 0.5)), 0.2)), 0.85)
    ring = mix(sine_sweep(seconds(0.5), 3300, 4900, 6.5), scale(sine_sweep(seconds(0.5), 6600, 9800, 9.0), 0.3))
    s["S_Shing"] = normalize(mix(scale(shaped(ring, 0.002, 0.4), 0.7), scale(highpass(noise_burst(0.14, 0.6, 0.01, 0.8), 0.1), 0.6), scale(click(seconds(0.05), 0.9, 0.003), 0.5)), 0.7)
    gore = scale(thump(100, 42, 0.2, 9.0), 1.0)
    for delay, f in ((0.0, 0.35), (0.035, 0.28), (0.08, 0.22)):
        gore = mix(gore, delayed(scale(shaped(lowpass(noise(seconds(0.07)), lambda i, f=f: f), 0.001, 0.06), 1.2), delay))
    s["S_Gore"] = normalize(mix(gore, scale(click(seconds(0.04), 0.7, 0.003), 0.6)), 0.8)
    return s


def bell(f, length, decay=6.0):
    """A pure bell: a fundamental with a bright inharmonic overtone, quick attack, smooth decay."""
    n = seconds(length)
    tone = mix(scale(sine_sweep(n, f, f, decay), 1.0), scale(sine_sweep(n, f * 2.76, f * 2.76, decay * 1.8), 0.22),
               scale(sine_sweep(n, f * 5.4, f * 5.4, decay * 3.0), 0.08))
    return [a * e for a, e in zip(tone, envelope(n, seconds(0.002), seconds(0.05), 1.0))]


def swell(f, length, glide):
    """A warm, soft-attack swell: low harmonics only, rising by `glide` Hz. No click, no bell tone."""
    n = seconds(length)
    body = mix(sine_sweep(n, f, f + glide, 0.0), scale(sine_sweep(n, 2 * f, 2 * (f + glide), 0.0), 0.35),
               scale(sine_sweep(n, 3 * f, 3 * (f + glide), 0.0), 0.12))
    return [a * e for a, e in zip(body, envelope(n, seconds(0.07), seconds(0.16), 1.5))]


def make_ui_and_combo_sounds():
    sounds = {}
    # Menu: a very soft high tick on hover, a slightly lower, firmer click on press (both quiet).
    n = seconds(0.03)
    sounds["S_UiHover"] = normalize(mix(scale(bell(2400, 0.03, 40.0), 0.6), click(n, 0.7, 0.002)), 0.25)
    n = seconds(0.06)
    sounds["S_UiClick"] = normalize(mix(scale(sine_sweep(n, 700, 420, 10.0), 0.7), click(n, 0.6, 0.003)), 0.4)

    # Parry: a soft dry tick. Perfect parry: ear candy, a click, two bell notes a fifth apart that resolve
    # upward, a short low thump and a faint shimmer, all high and bright so nothing else sounds like it.
    n = seconds(0.09)
    sounds["S_Parry"] = normalize(mix(click(n, 0.6, 0.004), scale(bell(1500, 0.09, 30.0), 0.5)), 0.45)
    n = seconds(0.55)
    shimmer = [a * e for a, e in zip(highpass(noise(n), 0.5), envelope(n, seconds(0.01), seconds(0.45), 2.5))]
    note1 = bell(1318.5, 0.5)
    note2 = [0.0] * seconds(0.07) + bell(1975.5, 0.45)
    thump = scale(sine_sweep(seconds(0.12), 110, 48, 14.0), 0.9)
    sounds["S_PerfectParry"] = normalize(mix(click(n, 0.8, 0.003), note1, scale(note2, 0.85), thump, scale(shimmer, 0.05)), 0.9)

    # Rank-ups: warm, low and quiet, one step higher per rank (C is barely there).
    for name, f, length, peak in (("S_RankUp_C", 196.0, 0.22, 0.12), ("S_RankUp_B", 220.0, 0.28, 0.25), ("S_RankUp_A", 247.0, 0.32, 0.3),
                                  ("S_RankUp_S", 262.0, 0.4, 0.35)):
        sounds[name] = normalize(swell(f, length, f * 0.18), peak)
    return sounds
def resonator(samples, freq, bandwidth):
    """Two-pole resonant filter: a single formant at freq (Hz) with the given bandwidth (Hz)."""
    r = math.exp(-math.pi * bandwidth / RATE)
    b1 = 2 * r * math.cos(2 * math.pi * freq / RATE)
    b2 = -r * r
    gain = 1 - r
    out, y1, y2 = [], 0.0, 0.0
    for s in samples:
        y = gain * s + b1 * y1 + b2 * y2
        out.append(y)
        y1, y2 = y, y1
    return out


def make_huh():
    n = seconds(0.26)
    # Voice: a buzzy pulse train (rich in harmonics) gliding from 165 Hz down to 115 Hz, starting
    # after the breath.
    voice, phase = [], 0.0
    for i in range(n):
        t = i / n
        f0 = 165 - 50 * t
        phase += f0 / RATE
        if phase >= 1.0:
            phase -= 1.0
        voice.append(1.0 - 2.0 * phase)  # sawtooth
    voice_env = [min(1.0, max(0.0, (i - seconds(0.03)) / seconds(0.03))) * math.exp(-5.0 * i / n) for i in range(n)]
    voice = [v * e for v, e in zip(voice, voice_env)]
    # Breath: noise, loud at the start ("h") then a quieter breathiness under the vowel.
    breath_env = [(1.0 if i < seconds(0.045) else 0.25) * min(1.0, i / seconds(0.01)) * math.exp(-4.0 * i / n) for i in range(n)]
    breath = [a * e for a, e in zip(noise(n), breath_env)]
    source = mix(scale(voice, 0.8), scale(breath, 0.5))
    # The "uh" vowel: formants around 640, 1190 and 2390 Hz.
    vowel = mix(scale(resonator(source, 640, 90), 1.0), scale(resonator(source, 1190, 110), 0.6), scale(resonator(source, 2390, 160), 0.3))
    fade_out = envelope(n, 1, seconds(0.08), 1.5)
    return normalize([v * e for v, e in zip(vowel, fade_out)], 0.75)


def write_wav(path, samples):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, s)) * 32767)) for s in samples))


def import_wav(path, name):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    folder = SUBFOLDER.get(name)
    dest = DEST + "/" + folder if folder else DEST
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset_path = "{}/{}".format(dest, name)
    sound = unreal.load_asset(asset_path)
    if not isinstance(sound, unreal.SoundWave):
        raise RuntimeError("Import of {} did not produce a SoundWave (got {})".format(path, sound))
    if name in ("S_SlideLoop", "S_WallRunLoop"):
        sound.set_editor_property("looping", True)
        unreal.EditorAssetLibrary.save_asset(asset_path)
    unreal.log_warning("SFX imported {} ({:.2f} s)".format(asset_path, sound.get_editor_property("duration")))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    only = {s.strip() for s in os.environ.get("PRESSURE_SFX_ONLY", "").split(",") if s.strip()}
    for name, samples in make_sounds().items():
        if only and name not in only:
            continue
        path = os.path.join(OUT_DIR, name + ".wav")
        write_wav(path, samples)
        import_wav(path, name)


main()
