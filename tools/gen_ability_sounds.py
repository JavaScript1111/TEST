#!/usr/bin/env python3
"""Synthesize ability WAV sound effects into assets/audio/sfx/.

Every effect is original: it is computed from oscillators, noise and envelopes,
never cut from a sample library. Each file carries the project's copyright
notice in a RIFF INFO chunk through ``tools/audio_rights.py``.
"""

from __future__ import annotations

import math
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import audio_rights  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "assets" / "audio" / "sfx"
RATE = 22050


def synth(seconds: float, fn) -> list[int]:
    n = int(RATE * seconds)
    out = []
    for i in range(n):
        t = i / RATE
        v = fn(t, i)
        v = max(-1.0, min(1.0, v))
        out.append(int(v * 32767 * 0.85))
    return out


def save(name: str, samples: list[int]) -> None:
    path = OUT / name
    pcm = b"".join(struct.pack("<h", s) for s in samples)
    audio_rights.write_wav(path, 1, RATE, pcm, path.stem, "tools/gen_ability_sounds.py")
    print("%s: %d сэмплов" % (name, len(samples)))


def env(t: float, dur: float, attack: float = 0.005) -> float:
    if t < attack:
        return t / attack
    k = (t - attack) / max(0.001, dur - attack)
    return max(0.0, 1.0 - k) ** 1.6


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    rng = random.Random(42)
    noise = [rng.uniform(-1, 1) for _ in range(RATE)]

    def nz(t: float) -> float:
        return noise[int(t * RATE) % RATE]

        # Punch: a short muffled click plus a low chirp push 200 -> 60 Hz.
        # It used to be a long burst of white noise - it sounded like falling sand,
        # so the noise stays on the first ~20 ms and the body is a clean falling tone
        # with a second harmonic (audible on small speakers too).
    def punch(t: float, i: int) -> float:
        snap = 0.35 * nz(t * 3.1) * math.exp(-t * 110)
        ph = 2 * math.pi * (200 * t - 345 * t * t)
        body = 0.8 * math.sin(ph) * math.exp(-t * 16)
        h2 = 0.3 * math.sin(2 * ph) * math.exp(-t * 22)
        return 0.85 * (snap + body + h2)
    save("punch.wav", synth(0.20, punch))

        # Dash: a noise whistle, volume in a hump, the tone going up.
    save("dash.wav", synth(0.35, lambda t, i:
                           math.sin(math.pi * min(1.0, t / 0.35)) ** 1.5 *
                           (0.5 * nz(t * (1 + t * 2)) + 0.25 * math.sin(2 * math.pi * (300 + 900 * t) * t))))

        # Astra grab: a zoom 900 -> 180 with vibrato.
    save("grab.wav", synth(0.40, lambda t, i:
                           env(t, 0.40, 0.01) * 0.55 *
                           math.sin(2 * math.pi * (900 - 1750 * t) * t + 0.6 * math.sin(2 * math.pi * 30 * t))))

        # Santa gift: three bells E5-G5-C6.
    def gift(t: float, i: int) -> float:
        v = 0.0
        for start, freq in ((0.0, 659.25), (0.12, 783.99), (0.24, 1046.5)):
            if t >= start:
                lt = t - start
                v += 0.33 * math.exp(-lt * 9) * (math.sin(2 * math.pi * freq * lt) +
                                                0.4 * math.sin(2 * math.pi * freq * 2 * lt))
        return v
    save("gift.wav", synth(0.55, gift))

    # ebuC's station: metal clang plus a short beep.
    def station(t: float, i: int) -> float:
        clang = math.exp(-t * 16) * (0.4 * math.sin(2 * math.pi * 620 * t) +
                                     0.3 * math.sin(2 * math.pi * 935 * t) +
                                     0.2 * math.sin(2 * math.pi * 1470 * t))
        beep = 0.25 * math.sin(2 * math.pi * 1250 * t) if 0.16 < t < 0.28 else 0.0
        return clang + beep * env(t, 0.35)
    save("station.wav", synth(0.35, station))

    # Santa Snowflake: a cold glass shimmer, distinct from the Gift bells.
    def snowflake(t: float, i: int) -> float:
        e = env(t, 0.48, 0.008)
        glint = (0.35 * math.sin(2 * math.pi * 1320 * t) +
                 0.25 * math.sin(2 * math.pi * 1760 * t + 0.3) +
                 0.18 * math.sin(2 * math.pi * 2490 * t + 0.7))
        sparkle = 0.12 * nz(t * 5.7) * (0.5 + 0.5 * math.sin(2 * math.pi * 38 * t))
        return e * (glint + sparkle)
    save("snowflake.wav", synth(0.48, snowflake))

    # Christmas snowball: packed snow leaving the hand, with a soft low thump.
    def snowball(t: float, i: int) -> float:
        throw = 0.48 * nz(t * (2.5 + 8 * t)) * math.exp(-t * 16)
        thump = 0.42 * math.sin(2 * math.pi * (145 - 260 * t) * t) * math.exp(-t * 20)
        return env(t, 0.22, 0.003) * (throw + thump)
    save("snowball.wav", synth(0.22, snowball))

    # ebuC Ball: a compact digital launch and elastic bounce tone.
    def ball(t: float, i: int) -> float:
        f = 310 + 1450 * t
        arcade = 0.55 * math.sin(2 * math.pi * f * t)
        elastic = 0.28 * math.sin(2 * math.pi * (780 - 900 * t) * t)
        click = 0.16 * nz(t * 7.0) * math.exp(-t * 90)
        return env(t, 0.32, 0.004) * (arcade + elastic + click)
    save("ball.wav", synth(0.32, ball))

    # Astra Shield: a rounded energy field swelling upward.
    def shield(t: float, i: int) -> float:
        rise = math.sin(math.pi * min(1.0, t / 0.38))
        ph = 2 * math.pi * (150 * t + 420 * t * t)
        return rise * (0.52 * math.sin(ph) + 0.24 * math.sin(2 * ph) +
                       0.10 * nz(t * 0.8))
    save("shield.wav", synth(0.38, shield))

    # Astra Strike: a sharp directional whoosh followed by a clean impact.
    def strike(t: float, i: int) -> float:
        whoosh = 0.42 * nz(t * (3.0 + 12 * t)) * math.sin(math.pi * min(1.0, t / 0.28))
        ph = 2 * math.pi * (520 * t - 650 * t * t)
        hit = 0.62 * math.sin(ph) * math.exp(-t * 18)
        return env(t, 0.30, 0.002) * (whoosh + hit)
    save("strike.wav", synth(0.30, strike))

    # Back dash: a falling reverse sweep, unlike the normal forward dash.
    def back_dash(t: float, i: int) -> float:
        e = math.sin(math.pi * min(1.0, t / 0.28))
        ph = 2 * math.pi * (980 * t - 1420 * t * t)
        return e * (0.42 * math.sin(ph) + 0.28 * nz((0.28 - t) * 3.2))
    save("back_dash.wav", synth(0.28, back_dash))

    # Izum Reroll: three short digital pips stepping upward.
    def reroll(t: float, i: int) -> float:
        value = 0.0
        for start, freq in ((0.00, 520), (0.085, 690), (0.17, 910)):
            if start <= t < start + 0.10:
                lt = t - start
                value += 0.52 * math.sin(2 * math.pi * freq * lt) * env(lt, 0.10, 0.004)
        return value
    save("reroll.wav", synth(0.29, reroll))

    # Cancel: a short power-down sweep with a dry cutoff.
    def cancel(t: float, i: int) -> float:
        ph = 2 * math.pi * (760 * t - 1550 * t * t)
        return env(t, 0.22, 0.002) * (0.58 * math.sin(ph) + 0.17 * nz(t * 4.0))
    save("cancel.wav", synth(0.22, cancel))

        # Overclock: a sweep 180 -> 1400 Hz with sparks.
    save("overclock.wav", synth(0.50, lambda t, i:
                                env(t, 0.50, 0.02) * (0.45 * math.sin(2 * math.pi * (180 + 2440 * t) * t) +
                                                      0.18 * math.sin(2 * math.pi * (720 + 9760 * t) * t))))

        # Button click: the familiar soft ui blip - a warm 1.7 kHz tone that
        # falls away over 45 ms - and only a whisper of noise on the very start.
        # It used to be exactly this until the sound set was rebuilt; this time
        # the file is generated, so it no longer comes from an old upload.
    def click(t: float, i: int) -> float:
        tone = 0.95 * math.sin(2 * math.pi * 1700 * t) * math.exp(-t * 62)
        head = 0.22 * nz(t * 4.1) * math.exp(-t * 180)
        return math.sin(math.pi * min(1.0, t / 0.045)) * (tone + head)
    save("button_click.wav", synth(0.045, click))

        # Zombie punch: the same push as the normal punch plus a growl - a saw
        # 105 -> 50 Hz with tremolo - and a bit of crunch. The growl used to slide to
        # 18 Hz (inaudible on small speakers) and left only hissing noise.
    def zpunch(t: float, i: int) -> float:
        ph = 2 * math.pi * (210 * t - 387 * t * t)
        thump = 0.8 * math.sin(ph) * math.exp(-t * 13)
        f = 105 - 145 * t
        saw = 2 * ((f * t) % 1.0) - 1
        growl = 0.42 * saw * (0.65 + 0.35 * math.sin(2 * math.pi * 10 * t)) * math.exp(-t * 6)
        grit = 0.15 * nz(t * 1.7) * math.exp(-t * 9)
        return env(t, 0.38, 0.004) * 0.95 * (thump + growl + grit)
    save("zombie_punch.wav", synth(0.38, zpunch))

        # Zombie dash: a moan - a sine 320 -> 85 with tremolo plus noisy breath.
    def zdash(t: float, i: int) -> float:
        f = 320 - 470 * t
        moan = math.sin(2 * math.pi * f * t) * (0.65 + 0.35 * math.sin(2 * math.pi * 9 * t))
        return math.sin(math.pi * min(1.0, t / 0.5)) * (0.5 * moan + 0.3 * nz(t * 0.7))
    save("zombie_dash.wav", synth(0.50, zdash))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
