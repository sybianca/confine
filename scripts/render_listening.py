#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""CONF-18: render the listening set with confine-render.

Sources are synthesized here (original material, nothing sampled) unless a file
of the same name exists in build/sources/CONF-18/. The spoken voice uses the
macOS `say` command. The script never writes into the sources folder. No audio is ever committed: everything goes under build/.
"""

import json
import math
import random
import subprocess
import tempfile
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RENDERER = ROOT / "build/macos-release/tools/confine-render/confine-render"
SOURCES = ROOT / "build/sources/CONF-18"
RENDERS = ROOT / "build/renders/CONF-18"

RATE = 48000
SOURCE_PEAK = 10 ** (-6 / 20)
FULL_SCALE_24 = 2 ** 23 - 1
EDGE_FADE_S = 0.005
VOICE = "Thomas"
VOICE_TEXT = (
    "La pluie s'arrête. [[slnc 1200]] Sous la voûte, chaque pas résonne. "
    "[[slnc 1500]] Ici, plus personne ne parle. [[slnc 1200]] Écoute."
)

# name: (silence appended for the tail in seconds, parameters)
AMBIENCES = {
    "room": (2.0, dict(pre_delay=10, size=40, spread=80, density=100, decay=0.8,
                       mod_rate=0.5, mod_depth=3, low_decay=80, high_decay=60, mix=30)),
    "echo": (4.0, dict(pre_delay=0, size=375, spread=0, density=0, decay=3,
                       mod_rate=0.3, mod_depth=6, low_decay=80, high_decay=60, mix=35)),
    "wash": (25.0, dict(pre_delay=60, size=600, spread=100, density=100, decay=25,
                        mod_rate=0.25, mod_depth=12, low_decay=70, high_decay=40, mix=45)),
}
# Wet-only controls on the long wash, to hear what the modulation does.
CONTROL_SOURCES = ("snare", "synth")
CONTROL_DEPTHS = (0, 12)


def silence(seconds):
    return [0.0] * int(seconds * RATE)


def add(target, start_s, samples, gain=1.0):
    start = int(start_s * RATE)
    for i, x in enumerate(samples[: max(0, len(target) - start)]):
        target[start + i] += gain * x


def hz(midi):
    return 440.0 * 2 ** ((midi - 69) / 12)


def snare_hit(rng):
    out, low = [], 0.0
    for i in range(int(0.45 * RATE)):
        t = i / RATE
        noise = rng.uniform(-1, 1)
        low += 0.25 * (noise - low)
        body = math.sin(2 * math.pi * 185 * t) + 0.6 * math.sin(2 * math.pi * 330 * t)
        out.append(0.8 * (noise - low) * math.exp(-t / 0.09) + 0.5 * body * math.exp(-t / 0.05))
    return out


def kick_hit():
    out, phase = [], 0.0
    for i in range(int(0.35 * RATE)):
        t = i / RATE
        phase += 2 * math.pi * (48 + 90 * math.exp(-t / 0.03)) / RATE
        out.append(math.sin(phase) * math.exp(-t / 0.11))
    return out


def hat_hit(rng):
    out, previous = [], 0.0
    for i in range(int(0.08 * RATE)):
        noise = rng.uniform(-1, 1)
        out.append(0.5 * (noise - previous) * math.exp(-i / (0.015 * RATE)))
        previous = noise
    return out


def pluck(midi, seconds, rng):
    """Karplus-Strong string, tuned by an all-pass fraction of a sample."""
    period = RATE / hz(midi) - 0.5
    length = int(period - 0.1)
    frac = period - length
    coeff = (1 - frac) / (1 + frac)
    line = [rng.uniform(-1, 1) for _ in range(length)]
    for _ in range(2):  # soften the pick
        line = [0.5 * (line[i] + line[i - 1]) for i in range(length)]
    out, previous, ap_in, ap_out = [], 0.0, 0.0, 0.0
    for i in range(int(seconds * RATE)):
        x = line[i % length]
        lowpassed = 0.997 * 0.5 * (x + previous)
        previous = x
        y = coeff * (lowpassed - ap_out) + ap_in
        ap_in, ap_out = lowpassed, y
        line[i % length] = y
        out.append(x)
    return out


def piano_note(midi, seconds, rng):
    f0, b = hz(midi), 0.0004
    out = silence(seconds)
    for n in range(1, 11):
        f = n * f0 * math.sqrt(1 + b * n * n)
        tau, amp = 2.4 / (1 + 0.55 * (n - 1)), 1.0 / n ** 1.4
        step, decay = 2 * math.pi * f / RATE, math.exp(-1 / (tau * RATE))
        envelope = amp
        for i in range(len(out)):
            out[i] += envelope * math.sin(step * i)
            envelope *= decay
    attack, release = int(0.004 * RATE), int(0.12 * RATE)
    for i in range(attack):
        out[i] = out[i] * i / attack + rng.uniform(-0.2, 0.2) * (1 - i / attack) * i / attack
    for i in range(release):
        out[-1 - i] *= i / release
    return out


def pad_note(midi, seconds, attack_s, release_s):
    f0 = hz(midi)
    partials = [(2 * math.pi * n * f0 / RATE, 1.0 / n ** 1.3) for n in range(1, 15) if n * f0 < 6000]
    out = []
    for i in range(int(seconds * RATE)):
        t = i / RATE
        envelope = min(1.0, t / attack_s, (seconds - t) / release_s)
        out.append(envelope * sum(a * math.sin(w * i) for w, a in partials))
    return out


def make_snare(rng):
    out = silence(6.5)
    for start in (0.1, 1.6, 3.1, 3.6, 5.1):
        add(out, start, snare_hit(rng))
    return [out]


def make_guitar(rng):
    out = silence(10.0)
    for i, midi in enumerate((40, 47, 52, 55, 59, 64, 59, 55)):
        add(out, 0.1 + 0.45 * i, pluck(midi, 2.0, rng))
    for i, midi in enumerate((45, 52, 57, 60, 64)):
        add(out, 5.2 + 0.025 * i, pluck(midi, 4.0, rng))
    return [out]


def make_piano(rng):
    out = silence(11.0)
    for start, midi in ((0.1, 72), (1.3, 67), (2.5, 63), (3.7, 48)):
        add(out, start, piano_note(midi, 1.4, rng))
    for start, chord in ((5.2, (53, 60, 65, 69, 72)), (8.0, (48, 55, 64, 67, 71))):
        for midi in chord:
            add(out, start, piano_note(midi, 2.6, rng))
    return [out]


def make_synth(_rng):
    out = silence(8.0)
    for midi in (45, 57, 60, 64, 71):
        add(out, 0.1, pad_note(midi, 7.0, 0.4, 1.0))
    return [out]


def make_mix(rng):
    left, right = silence(16.0), silence(16.0)

    def both(start, samples, gain_left, gain_right):
        add(left, start, samples, gain_left)
        add(right, start, samples, gain_right)

    beat = 0.5  # 120 BPM
    chords = ((57, 60, 64), (53, 57, 60), (48, 55, 64), (55, 59, 62))
    melody = (76, 74, 72, 69, 72, 74, 71, 67)
    kick, snare = kick_hit(), snare_hit(rng)
    for bar, chord in enumerate(chords * 2):
        start = bar * 4 * beat
        for midi, (gl, gr) in zip(chord, ((0.16, 0.06), (0.1, 0.1), (0.06, 0.16))):
            both(start, pad_note(midi, 4 * beat, 0.05, 0.2), gl, gr)
        for b in range(4):
            both(start + b * beat, kick if b % 2 == 0 else snare, 0.6, 0.6)
            both(start + b * beat, pad_note(chord[0] - 24, 0.4, 0.01, 0.1), 0.3, 0.3)
            for half in (0, 1):
                both(start + (b + 0.5 * half) * beat, hat_hit(rng), 0.15, 0.3)
        both(start + beat, pluck(melody[bar], 1.4, rng), 0.45, 0.35)
    return [left, right]


def make_voice(_rng):
    with tempfile.TemporaryDirectory() as temp:
        path = Path(temp) / "voice.wav"
        subprocess.run(["say", "-v", VOICE, "-o", str(path), f"--data-format=LEI16@{RATE}", VOICE_TEXT], check=True)
        return read_pcm(path)


def finish(channels):
    """Short edge fades, then one common gain to SOURCE_PEAK."""
    fade = int(EDGE_FADE_S * RATE)
    for c in channels:
        for i in range(fade):
            c[i] *= i / fade
            c[-1 - i] *= i / fade
    gain = SOURCE_PEAK / max(abs(x) for c in channels for x in c)
    return [[gain * x for x in c] for c in channels]


def write_wav(path, channels):
    frames = bytearray()
    for frame in zip(*channels):
        for x in frame:
            frames += int(round(x * FULL_SCALE_24)).to_bytes(3, "little", signed=True)
    with wave.open(str(path), "wb") as f:
        f.setnchannels(len(channels))
        f.setsampwidth(3)
        f.setframerate(RATE)
        f.writeframes(bytes(frames))


def read_pcm(path):
    """PCM WAV supplied by the user (16 or 24 bit)."""
    with wave.open(str(path), "rb") as f:
        width, count, rate = f.getsampwidth(), f.getnchannels(), f.getframerate()
        data = f.readframes(f.getnframes())
    if rate != RATE or width not in (2, 3):
        raise SystemExit(f"{path}: expected 48 kHz, 16 or 24 bit PCM")
    scale = 2 ** (8 * width - 1)
    values = [int.from_bytes(data[i : i + width], "little", signed=True) / scale for i in range(0, len(data), width)]
    return [values[c::count] for c in range(count)]


def level_db(channels):
    values = [x for c in channels for x in c]
    peak = max(abs(x) for x in values)
    rms = math.sqrt(sum(x * x for x in values) / len(values))
    return 20 * math.log10(peak), 20 * math.log10(rms)


def render(source_path, out_path, parameters):
    command = [str(RENDERER), str(source_path), str(out_path)]
    for key, value in parameters.items():
        command += ["--set", f"{key}={value}"]
    return json.loads(subprocess.run(command, check=True, capture_output=True, text=True).stdout)


def main():
    makers = dict(snare=make_snare, voice=make_voice, guitar=make_guitar, piano=make_piano, synth=make_synth, mix=make_mix)
    RENDERS.mkdir(parents=True, exist_ok=True)
    print("| File | Duration | Dry peak | Dry RMS | Wet peak | Wet RMS |")
    print("| --- | --- | --- | --- | --- | --- |")
    for name in ("snare", "voice", "guitar", "piano", "synth", "mix"):
        supplied = SOURCES / f"{name}.wav"
        dry = read_pcm(supplied) if supplied.exists() else finish(makers[name](random.Random(name)))
        write_wav(RENDERS / f"in-{name}.wav", dry)

        jobs = [(f"{name}-{ambience}", tail, parameters) for ambience, (tail, parameters) in AMBIENCES.items()]
        if name in CONTROL_SOURCES:
            tail, parameters = AMBIENCES["wash"]
            jobs += [(f"{name}-wash-wet-depth{depth}", tail, dict(parameters, mix=100, mod_depth=depth))
                     for depth in CONTROL_DEPTHS]
        with tempfile.TemporaryDirectory() as temp:
            for job, tail, parameters in jobs:
                padded = [c + silence(tail) for c in dry]
                padded_path = Path(temp) / "in.wav"
                write_wav(padded_path, padded)
                report = render(padded_path, RENDERS / f"{job}.wav", parameters)
                dry_peak, dry_rms = level_db(padded)
                print(f"| {job} | {report['frames'] / RATE:.1f} s | {dry_peak:.1f} | {dry_rms:.1f} "
                      f"| {report['peak_dbfs']:.1f} | {report['rms_dbfs']:.1f} |", flush=True)


if __name__ == "__main__":
    main()
