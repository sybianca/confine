#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""CONF-40: blind comparison of Confine with reference reverbs.

    compare_references.py prepare   write input.wav, to be rendered wet-only through each reference
    compare_references.py auto      or: set and render the references itself, and save presets (macOS)
    compare_references.py blind     render Confine, align the wet levels, write anonymous files
    compare_references.py reveal    say which letter was which
    compare_references.py --self-test

Only the level and the decay time of the references' renders are measured. Everything goes under
build/renders/CONF-40; no audio is ever committed.
"""

import argparse
import json
import math
import random
import struct
import subprocess
import sys
import tempfile
import unittest
from array import array
from pathlib import Path

import render_listening as listening

RATE = listening.RATE
RENDERS = listening.ROOT / "build/renders/CONF-40"
REFERENCES = ("supermassive", "blackhole")
SOURCES = ("snare", "voice", "guitar", "piano", "synth", "mix")
LISTENED = ("snare", "voice", "mix")
LETTERS = "ABC"
PEAK_LIMIT = 10 ** (-1 / 20)
ALIGNMENT_LU = 0.5
DECAY_SOURCE = "snare"
DECAY_DROP_DB = 40.0
SNARE_LAST_HIT_S = 5.1
DECAY_WINDOW_S = 0.05
DRY_LEAK_CORRELATION = 0.7
# BS.1770: the two K-weighting biquads at 48 kHz (b0, b1, b2, a1, a2), then the gating.
K_WEIGHTING = ((1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585),
               (1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621))
LOUDNESS_OFFSET = -0.691
BLOCK_S, HOP_S = 0.4, 0.1
ABSOLUTE_GATE_LUFS, RELATIVE_GATE_LU = -70.0, -10.0


def read_wav(path):
    """48 kHz WAV as written by a host: PCM 16/24/32 or float 32/64, extensible or not."""
    data = Path(path).read_bytes()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise SystemExit(f"{path}: not a WAV file")
    chunks, position = {}, 12
    while position + 8 <= len(data):
        name, size = data[position : position + 4], struct.unpack_from("<I", data, position + 4)[0]
        chunks[name] = data[position + 8 : position + 8 + size]
        position += 8 + size + size % 2
    fmt, body = chunks[b"fmt "], chunks[b"data"]
    tag, count, rate = struct.unpack_from("<HHI", fmt)
    bits = struct.unpack_from("<H", fmt, 14)[0]
    if tag == 0xFFFE:
        tag = struct.unpack_from("<H", fmt, 24)[0]
    if rate != RATE:
        raise SystemExit(f"{path}: {rate} Hz, expected {RATE} Hz")
    if tag == 3 and bits in (32, 64):
        values = array("f" if bits == 32 else "d", body[: len(body) // (bits // 8) * (bits // 8)])
    elif tag == 1 and bits in (16, 24, 32):
        width, scale = bits // 8, 2 ** (bits - 1)
        values = [int.from_bytes(body[i : i + width], "little", signed=True) / scale
                  for i in range(0, len(body) - width + 1, width)]
    else:
        raise SystemExit(f"{path}: unsupported format {tag}, {bits} bit")
    return [list(values[c::count]) for c in range(count)]


def k_weighted(samples):
    for b0, b1, b2, a1, a2 in K_WEIGHTING:
        out, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
        for x in samples:
            y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
            x1, x2, y1, y2 = x, x1, y, y1
            out.append(y)
        samples = out
    return samples


def loudness_lufs(channels):
    """Gated integrated loudness, ITU-R BS.1770."""
    hop, per_block = int(HOP_S * RATE), round(BLOCK_S / HOP_S)
    hops = [0.0] * (len(channels[0]) // hop)
    for channel in channels:
        filtered = k_weighted(channel)
        for i in range(len(hops)):
            hops[i] += sum(x * x for x in filtered[i * hop : (i + 1) * hop])
    powers = [sum(hops[i : i + per_block]) / (per_block * hop) for i in range(len(hops) - per_block + 1)]

    def lufs(power):
        return LOUDNESS_OFFSET + 10 * math.log10(power)

    powers = [p for p in powers if p > 0 and lufs(p) > ABSOLUTE_GATE_LUFS]
    if not powers:
        raise SystemExit("silent audio: check that the effect was rendered")
    gate = lufs(sum(powers) / len(powers)) + RELATIVE_GATE_LU
    powers = [p for p in powers if lufs(p) > gate]
    return lufs(sum(powers) / len(powers))


def scaled(channels, gain):
    return [[gain * x for x in c] for c in channels]


def aligned_mixes(dry, wets, mix):
    """Brings every wet signal to the loudness of the first, then adds the same dry signal."""
    target = loudness_lufs(wets[0])
    aligned = [scaled(w, 10 ** ((target - loudness_lufs(w)) / 20)) for w in wets]
    mixes = [[[(1 - mix) * d + mix * w for d, w in zip(dc, wc)] for dc, wc in zip(dry, wet)] for wet in aligned]
    peak = max(abs(x) for m in mixes for c in m for x in c)
    if peak > PEAK_LIMIT:
        gain = PEAK_LIMIT / peak
        mixes, aligned = [scaled(m, gain) for m in mixes], [scaled(w, gain) for w in aligned]
    return mixes, aligned


def decay_seconds(channels, after_s, drop_db):
    """Time after `after_s` until the level stays `drop_db` under its peak; None if it never does."""
    window, start = int(DECAY_WINDOW_S * RATE), int(after_s * RATE)
    levels = []
    for i in range(start, len(channels[0]) - window + 1, window):
        levels.append(sum(x * x for c in channels for x in c[i : i + window]))
    peak = max(levels)
    floor = peak * 10 ** (-drop_db / 10)
    last = max(i for i, level in enumerate(levels) if level > floor)
    if last == len(levels) - 1:
        return None
    return (last + 1 - levels.index(peak)) * DECAY_WINDOW_S


def write_blind_set(folder, sets, rng):
    """sets: {name: {effect: channels}}. Writes blind/<name>-<letter>.wav, the key and the sheet."""
    key_path, sheet = folder / ".key.json", folder / "sheet.md"
    if key_path.exists() or sheet.exists():
        raise SystemExit(f"{folder} already holds a blind set and maybe notes: move it away first")
    (folder / "blind").mkdir(parents=True, exist_ok=True)
    key, lines = {}, ["# CONF-40 listening sheet", "", "Same volume for A, B and C. Notes before `reveal`.", ""]
    for name, effects in sets.items():
        order = list(effects)
        rng.shuffle(order)
        key[name] = dict(zip(LETTERS, order))
        lines += [f"## {name}", "", "Preferred: ", ""]
        for letter, effect in key[name].items():
            listening.write_wav(folder / "blind" / f"{name}-{letter}.wav", effects[effect])
            lines.append(f"- {letter}: ")
        lines.append("")
    key_path.write_text(json.dumps(key, indent=1))
    sheet.write_text("\n".join(lines))
    return key


def clipped(channels):
    return [[max(-1.0, min(x, listening.FULL_SCALE_24 / 2 ** 23)) for x in c] for c in channels]


def dry_sources():
    for name in SOURCES:
        supplied = listening.SOURCES / f"{name}.wav"
        if supplied.exists():
            channels = listening.read_pcm(supplied)
        else:
            maker = getattr(listening, f"make_{name}")
            channels = listening.finish(maker(random.Random(name)))
        yield name, channels if len(channels) == 2 else channels * 2


def prepare():
    tail = max(t for t, _ in listening.AMBIENCES.values())
    left, right, segments = [], [], {}
    for name, (l, r) in dry_sources():
        length = len(l) + int(tail * RATE)
        segments[name] = [len(left), length]
        left += l + listening.silence(tail)
        right += r + listening.silence(tail)
    RENDERS.mkdir(parents=True, exist_ok=True)
    (RENDERS / "exports").mkdir(exist_ok=True)
    listening.write_wav(RENDERS / "input.wav", [left, right])
    (RENDERS / "segments.json").write_text(json.dumps(segments, indent=1))
    print(f"{RENDERS / 'input.wav'}: {len(left) / RATE:.0f} s")
    print("Expected wet-only renders, in exports/:")
    for reference in REFERENCES:
        for ambience in listening.AMBIENCES:
            print(f"  {reference}-{ambience}.wav")


def blind():
    segments = json.loads((RENDERS / "segments.json").read_text())
    source = read_wav(RENDERS / "input.wav")
    frames = len(source[0])
    missing = [f"{r}-{a}.wav" for r in REFERENCES for a in listening.AMBIENCES
               if not (RENDERS / "exports" / f"{r}-{a}.wav").exists()]
    if missing:
        raise SystemExit("missing in exports/: " + ", ".join(missing))

    def cut(channels, name):
        start, length = segments[name]
        return [c[start : start + length] for c in channels]

    sets, wet_files = {}, {}
    for ambience, (_, parameters) in listening.AMBIENCES.items():
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "confine.wav"
            listening.render(RENDERS / "input.wav", path, dict(parameters, mix=100))
            wets = {"confine": read_wav(path)}
        for reference in REFERENCES:
            channels = read_wav(RENDERS / "exports" / f"{reference}-{ambience}.wav")
            if len(channels) != 2 or len(channels[0]) < frames:
                raise SystemExit(f"{reference}-{ambience}.wav: expected stereo, at least {frames / RATE:.1f} s")
            wets[reference] = [c[:frames] for c in channels]
            dry, wet = cut(source, "snare")[0], cut(wets[reference], "snare")[0]
            norm = math.sqrt(sum(x * x for x in dry) * sum(y * y for y in wet))
            if norm and sum(x * y for x, y in zip(dry, wet)) / norm > DRY_LEAK_CORRELATION:
                print(f"WARNING: {reference}-{ambience}.wav looks like it holds the dry signal: set Mix to 100 %")
        for effect, channels in wets.items():
            fall = decay_seconds(cut(channels, DECAY_SOURCE), SNARE_LAST_HIT_S, DECAY_DROP_DB)
            shown = "longer than the segment" if fall is None else f"{fall:.1f} s"
            print(f"{ambience:5} {effect:13} -{DECAY_DROP_DB:.0f} dB after {shown}")
        for name in LISTENED:
            mixes, aligned = aligned_mixes(cut(source, name), [cut(w, name) for w in wets.values()],
                                           parameters["mix"] / 100)
            sets[f"{name}-{ambience}"] = dict(zip(wets, mixes))
            wet_files[f"{name}-{ambience}"] = dict(zip(wets, aligned))
            print(f"  {name}-{ambience} aligned", flush=True)

    key = write_blind_set(RENDERS, sets, random.SystemRandom())
    (RENDERS / "blind/wet").mkdir(exist_ok=True)
    worst = 0.0
    for name, letters in key.items():
        levels = []
        for letter, effect in letters.items():
            path = RENDERS / "blind/wet" / f"{name}-{letter}.wav"
            listening.write_wav(path, clipped(wet_files[name][effect]))
            levels.append(loudness_lufs(read_wav(path)))
        worst = max(worst, max(levels) - min(levels))
    print(f"wet loudness spread in the written files: {worst:.2f} LU (limit {ALIGNMENT_LU})")
    if worst > ALIGNMENT_LU:
        raise SystemExit("alignment failed")


HOST_SOURCE = listening.ROOT / "scripts/au_render.swift"
HOST = listening.ROOT / "build/tools/au_render"
PRESETS = Path.home() / "Library/Audio/Presets"
PRESET_FOLDERS = {"confine": "Confine Project/Confine", "supermassive": "Valhalla DSP, LLC/ValhallaSupermassive",
                  "blackhole": "Eventide/Blackhole (No MIDI)"}
UNITS = {"confine": ("aufx", "Cnfn", "Cnfp"), "supermassive": ("aufx", "sMas", "oDin"),
         "blackhole": ("aufx", "HOLE", "TIDE")}
DECAY_TOLERANCE = 0.2  # beyond this the match is reported as poor; nothing fails
ECHO_S = 0.375
# Starting points chosen from the parameter names; the setting in `tuned` then follows Confine's decay time.
# "name" is in the unit's own range, "name:" in its own words.
SETTINGS = {
    "supermassive": {
        "room": dict(tuned="Feedback", base={"DelaySync": 0, "Delay_Ms": 0.05, "Density": 0.8}),
        "echo": dict(tuned="Feedback", base={"DelaySync": 0, "Density": 0}, delay="Delay_Ms"),
        "wash": dict(tuned="Feedback", base={"DelaySync": 0, "Delay_Ms": 0.6, "Density": 0.8}),
    },
    "blackhole": {
        "room": dict(tuned="Gravity", low=0.5, base={"Size": 0.1, "Predelay": 0, "Feedback": 0}),
        "echo": dict(tuned="Feedback", high=0.99, base={"Size": 0.0, "Gravity": 0.55}, delay="Predelay"),
        "wash": dict(tuned="Gravity", low=0.5, base={"Size": 0.9, "Predelay:": 60, "Feedback": 0}),
    },
}
CONFINE_NAMES = dict(pre_delay=("Pre-delay", "ms"), size=("Size", "ms"), spread=("Spread", "%"),
                     density=("Density", "%"), decay=("Decay", "s"), mod_rate=("Rate", "Hz"),
                     mod_depth=("Depth", "cents"), low_decay=("Low decay", "%"), high_decay=("High decay", "%"),
                     mix=("Mix", "%"))


def build_host():
    if not HOST.exists() or HOST.stat().st_mtime < HOST_SOURCE.stat().st_mtime:
        HOST.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run(["swiftc", "-O", str(HOST_SOURCE), "-o", str(HOST)], check=True)


def host(command, effect, files, parameters):
    words = [f"{name}={value}" for name, value in parameters.items()]
    return subprocess.run([str(HOST), command, *UNITS[effect], *map(str, files), *words],
                          check=True, capture_output=True, text=True).stdout


def auto():
    build_host()
    segments = json.loads((RENDERS / "segments.json").read_text())
    source = read_wav(RENDERS / "input.wav")
    start, length = segments[DECAY_SOURCE]
    exports = RENDERS / "exports"
    taken = [f"{r}-{a}.wav" for r in REFERENCES for a in listening.AMBIENCES if (exports / f"{r}-{a}.wav").exists()]
    if taken:
        raise SystemExit("already in exports/, move them away first: " + ", ".join(taken))
    with tempfile.TemporaryDirectory() as temp:
        temp = Path(temp)
        excerpt, impulse, out = temp / "excerpt.wav", temp / "impulse.wav", temp / "out.wav"
        listening.write_wav(excerpt, [c[start : start + length] for c in source])
        listening.write_wav(impulse, [[0.5] + [0.0] * (3 * RATE)] * 2)

        def rendered(effect, path, parameters):
            host("render", effect, (path, out), parameters)
            return read_wav(out)

        def fall(channels):
            return decay_seconds(channels, SNARE_LAST_HIT_S, DECAY_DROP_DB)

        for ambience, (_, confine) in listening.AMBIENCES.items():
            wet = temp / "confine.wav"
            listening.render(excerpt, wet, dict(confine, mix=100))
            target = fall(read_wav(wet))
            for reference in REFERENCES:
                plan = SETTINGS[reference][ambience]
                parameters = dict(plan["base"], Mix=1)
                if "delay" in plan:
                    name = plan["delay"]
                    parameters[name], got = tune(
                        lambda x: first_arrival_s(rendered(reference, impulse, {**parameters, name: x, plan["tuned"]: 0.3})),
                        ECHO_S, 0.0, 0.9)
                    print(f"{ambience:5} {reference:13} first echo {1000 * got:.0f} ms")
                tuned = plan["tuned"]
                parameters[tuned], got = tune(
                    lambda x: fall(rendered(reference, excerpt, {**parameters, tuned: x})),
                    target, plan.get("low", 0.0), plan.get("high", 1.0), steps=9)
                poor = "  <- far from Confine" if abs(got - target) > DECAY_TOLERANCE * target else ""
                print(f"{ambience:5} {reference:13} -{DECAY_DROP_DB:.0f} dB after {got:.2f} s (Confine {target:.2f} s){poor}",
                      flush=True)
                host("render", reference, (RENDERS / "input.wav", exports / f"{reference}-{ambience}.wav"), parameters)
                # The preset is for listening by hand: same settings, at the Mix used for Confine.
                save_preset(reference, ambience, {**parameters, "Mix": None, "Mix:": confine["mix"]}
                            if reference == "blackhole" else {**parameters, "Mix": confine["mix"] / 100})
            save_preset("confine", ambience, {f"{CONFINE_NAMES[k][0]}:": f"{v} {CONFINE_NAMES[k][1]}"
                                              for k, v in confine.items()})


def save_preset(effect, ambience, parameters):
    path = PRESETS / PRESET_FOLDERS[effect] / f"CONF-40 {ambience}.aupreset"
    if path.exists():
        print(f"kept, already there: {path.name} ({effect})")
        return
    host("preset", effect, (path,), {name: value for name, value in parameters.items() if value is not None})


def reveal():
    for name, letters in json.loads((RENDERS / ".key.json").read_text()).items():
        print(f"{name:12} " + "  ".join(f"{letter}={effect}" for letter, effect in letters.items()))


def tune(measure, target, low, high, steps=12):
    """Bisects a setting whose measure rises with it; None means longer than can be measured.

    Returns the closest (setting, measure) met.
    """
    best = None
    for setting in [low, high] + [None] * steps:
        if setting is None:
            setting = (low + high) / 2
        got = measure(setting)
        if got is not None:
            if best is None or abs(got - target) < abs(best[1] - target):
                best = (setting, got)
            if setting not in (low, high):
                low, high = (setting, high) if got < target else (low, setting)
        elif setting not in (low, high):
            high = setting
    if best is None:
        raise SystemExit("nothing to measure in the whole range of the setting")
    return best


def first_arrival_s(channels):
    """Time of the first sample above a tenth of the peak."""
    peak = max(abs(x) for c in channels for x in c)
    return min(next(i for i, x in enumerate(c) if abs(x) > 0.1 * peak) for c in channels if any(c)) / RATE


def sine(seconds, peak=1.0, frequency=997.0):
    return [peak * math.sin(2 * math.pi * frequency * i / RATE) for i in range(int(seconds * RATE))]


def wav_bytes(format_tag, bits, channels, data, extensible=False):
    block = channels * bits // 8
    fmt = struct.pack("<HHIIHH", 0xFFFE if extensible else format_tag, channels, RATE, RATE * block, block, bits)
    if extensible:
        fmt += struct.pack("<HHIH", 22, bits, 0, format_tag) + bytes(14)
    body = b"WAVE" + b"fmt " + struct.pack("<I", len(fmt)) + fmt + b"data" + struct.pack("<I", len(data)) + data
    return b"RIFF" + struct.pack("<I", len(body)) + body


class SelfTest(unittest.TestCase):
    def test_reads_the_formats_a_host_exports(self):
        samples = [0.5, -0.25, 0.125, -0.5]  # two stereo frames
        pcm24 = b"".join(int(x * 2 ** 23).to_bytes(3, "little", signed=True) for x in samples)
        cases = [(1, 24, pcm24, False), (3, 32, struct.pack("<4f", *samples), False),
                 (3, 32, struct.pack("<4f", *samples), True), (3, 64, struct.pack("<4d", *samples), False),
                 (1, 16, struct.pack("<4h", *[int(x * 2 ** 15) for x in samples]), True)]
        with tempfile.TemporaryDirectory() as temp:
            for tag, bits, data, extensible in cases:
                path = Path(temp) / "a.wav"
                path.write_bytes(wav_bytes(tag, bits, 2, data, extensible))
                self.assertEqual(read_wav(path), [[0.5, 0.125], [-0.25, -0.5]], (tag, bits, extensible))

    def test_loudness_of_the_reference_sine(self):
        # ITU-R BS.1770: a 0 dBFS 997 Hz sine on one channel reads -3.01 LUFS.
        tone = sine(3.0)
        self.assertAlmostEqual(loudness_lufs([tone, [0.0] * len(tone)]), -3.01, delta=0.1)
        self.assertAlmostEqual(loudness_lufs([tone, tone]), 0.0, delta=0.1)

    def test_silence_after_the_sound_does_not_lower_the_loudness(self):
        tone = sine(3.0, 0.1)
        padded = tone + [0.0] * (20 * RATE)
        # The blocks straddling the end pass the gate: the standard itself loses 0.22 LU on 3 s.
        self.assertAlmostEqual(loudness_lufs([padded]), loudness_lufs([tone]), delta=0.3)

    def test_wet_parts_are_aligned_on_the_first_and_share_the_dry(self):
        dry = [sine(2.0, 0.2, 300.0)] * 2
        wets = [[sine(2.0, peak)] * 2 for peak in (0.1, 0.4, 0.02)]
        mixes, aligned = aligned_mixes(dry, wets, 0.4)
        levels = [loudness_lufs(w) for w in aligned]
        self.assertLessEqual(max(levels) - min(levels), 0.5)
        self.assertAlmostEqual(levels[0], loudness_lufs(wets[0]), delta=0.01)
        for mix, wet in zip(mixes, aligned):
            self.assertAlmostEqual(mix[0][100], 0.6 * dry[0][100] + 0.4 * wet[0][100], places=9)

    def test_a_loud_set_is_lowered_together(self):
        dry = [sine(1.0, 0.99, 300.0)]
        mixes, _ = aligned_mixes(dry, [[sine(1.0, 0.99)], [sine(1.0, 0.5)]], 0.5)
        self.assertAlmostEqual(max(abs(x) for m in mixes for c in m for x in c), 10 ** (-1 / 20), places=6)

    def test_decay_time(self):
        # An envelope falling 40 dB in 1 s, starting at 0.5 s.
        rng = random.Random(1)
        noise = [0.0] * (RATE // 2) + [rng.uniform(-1, 1) * 10 ** (-2 * i / RATE) for i in range(3 * RATE)]
        self.assertAlmostEqual(decay_seconds([noise], 0.5, 40.0), 1.0, delta=0.1)
        self.assertIsNone(decay_seconds([sine(2.0)], 0.0, 40.0))

    def test_tune_finds_the_setting_of_a_rising_measure(self):
        setting, got = tune(lambda x: 10 * x * x, 2.5, 0.0, 1.0)
        self.assertAlmostEqual(setting, 0.5, delta=0.01)
        self.assertAlmostEqual(got, 2.5, delta=0.05)

    def test_tune_treats_no_measure_as_too_long_and_keeps_the_closest(self):
        setting, got = tune(lambda x: None if x > 0.6 else 10 * x, 5.0, 0.0, 1.0)
        self.assertAlmostEqual(got, 5.0, delta=0.05)
        setting, got = tune(lambda x: 1.0 + x, 9.0, 0.0, 1.0)  # out of reach
        self.assertAlmostEqual(setting, 1.0, delta=0.01)

    def test_first_arrival(self):
        quiet = [0.0] * int(0.375 * RATE) + [0.5] + [0.0] * 100
        self.assertAlmostEqual(first_arrival_s([quiet, quiet]), 0.375, delta=1e-4)

    def test_blind_set_hides_the_names_and_keeps_the_key(self):
        sets = {f"snare-{i}": {name: [sine(0.1, peak)] for name, peak in
                               (("confine", 0.1), ("supermassive", 0.2), ("blackhole", 0.3))} for i in range(12)}
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            key = write_blind_set(folder, sets, random.Random(2))
            names = sorted(p.name for p in (folder / "blind").glob("snare-0-*"))
            self.assertEqual(names, ["snare-0-A.wav", "snare-0-B.wav", "snare-0-C.wav"])
            self.assertEqual(sorted(key["snare-0"].values()), ["blackhole", "confine", "supermassive"])
            self.assertGreater(len({tuple(v.values()) for v in key.values()}), 1)
            sheet = (folder / "sheet.md").read_text()
            self.assertNotIn("supermassive", sheet.lower())
            (folder / "sheet.md").write_text("my notes")
            with self.assertRaises(SystemExit):
                write_blind_set(folder, sets, random.Random(3))
            self.assertEqual((folder / "sheet.md").read_text(), "my notes")


if __name__ == "__main__":
    if "--self-test" in sys.argv:
        sys.argv.remove("--self-test")
        unittest.main()
    else:
        parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
        parser.add_argument("command", choices=("prepare", "auto", "blind", "reveal"))
        dict(prepare=prepare, auto=auto, blind=blind, reveal=reveal)[parser.parse_args().command]()
