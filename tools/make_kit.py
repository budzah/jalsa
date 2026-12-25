#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Budzah
"""Makes assets/kit/*.wav from two CC0 libraries. Run by hand, not by the build:
    python3 tools/make_kit.py PATH/TO/VCSL PATH/TO/VSCO-2-CE          (needs numpy)

What it aims at was measured on recordings of Gulf percussion (no sound of theirs is here): a big low drum at 60 to 100 Hz that rings for 300 to 450 ms, a second low drum near 150 Hz that
answers it, a row of frame drums that never strikes as one, bright skins and jingles up to 18 kHz.
A stroke here is a small mix: the same drum by several hands, a few milliseconds and a few cents apart."""
import pathlib
import struct
import sys
import wave

import numpy as np

OUT = pathlib.Path(__file__).resolve().parents[1] / "assets" / "kit"
SR = 44100


def read(p):
    b = p.read_bytes()
    i = b.find(b"fmt ")
    kind, ch, sr, _, _, bits = struct.unpack("<HHIIHH", b[i + 8:i + 24])
    j = b.find(b"data", i)
    d = b[j + 8:j + 8 + struct.unpack("<I", b[j + 4:j + 8])[0]]
    if bits == 16:
        x = np.frombuffer(d[:len(d) // 2 * 2], "<i2") / 32768.0
    elif bits == 24:
        a = np.frombuffer(d[:len(d) // 3 * 3], np.uint8).reshape(-1, 3).astype(np.int32)
        x = (((a[:, 0] | a[:, 1] << 8 | a[:, 2] << 16) << 8) >> 8) / 8388608.0
    else:
        x = np.frombuffer(d[:len(d) // 4 * 4], "<f4").astype(float)
    x = x[:len(x) // ch * ch].reshape(-1, ch).mean(1)
    if sr != SR:
        x = play(x, sr / SR)
    pk = np.abs(x).max()
    s = max(0, int(np.argmax(np.abs(x) > pk * 0.06)) - 40)              # from just before the skin moves
    return x[s:] / pk


def band(x, lo=None, hi=None, sr=SR):                                    # gentle slopes, no ringing
    X = np.fft.rfft(x, len(x) * 2)
    f = np.fft.rfftfreq(len(x) * 2, 1 / sr)
    g = np.ones_like(f)
    if lo:
        g *= 1 / np.sqrt(1 + (lo / np.maximum(f, 1e-3)) ** 6)
    if hi:
        g *= 1 / np.sqrt(1 + (f / hi) ** 8)
    return np.fft.irfft(X * g)[:len(x)]


def shelf(x, at, db, sr=SR):                                             # lifts (or cuts) all above `at`
    X = np.fft.rfft(x, len(x) * 2)
    f = np.fft.rfftfreq(len(x) * 2, 1 / sr)
    r = (f / at) ** 2
    return np.fft.irfft(X * (1 + 10 ** (db / 20) * r) / (1 + r))[:len(x)]


def dip(x, at, db, wide=0.55, sr=SR):                                   # a hollow (or a hill) around `at`, `wide` octaves
    X = np.fft.rfft(x, len(x) * 2)
    f = np.maximum(np.fft.rfftfreq(len(x) * 2, 1 / sr), 1)
    return np.fft.irfft(X * 10 ** (db / 20 * np.exp(-0.5 * (np.log2(f / at) / wide) ** 2)))[:len(x)]


def play(x, ratio):                                                     # the recording at another speed
    at = np.arange(0, len(x) - 2, ratio)
    i = at.astype(int)
    return x[i] + (x[i + 1] - x[i]) * (at - i)


def mix(parts, seconds):                                                 # (sound, gain, milliseconds late)
    n = int(seconds * SR)
    y = np.zeros(n)
    for x, g, late in parts:
        s = int(late * SR / 1000)
        k = min(n - s, len(x))
        y[s:s + k] += x[:k] * g
    return y


def finish(y, seconds, tail):                                            # an even end, and a soft shoulder on the peak
    n = int(seconds * SR)
    y = y[:n].copy()
    t = np.arange(len(y)) / SR
    y *= np.where(t > seconds - tail, 0.5 + 0.5 * np.cos(np.pi * np.clip((t - seconds + tail) / tail, 0, 1)), 1)
    y /= np.abs(y).max()
    y = np.tanh(0.9 * y) / np.tanh(0.9)
    return y


def write(name, y, rate, seconds, tail=0.06):
    y = finish(y, seconds, tail)
    if rate != SR:
        y = play(band(y, hi=rate * 0.47), SR / rate)
    y = np.round(y / np.abs(y).max() * 32000).astype("<i2")
    with wave.open(str(OUT / f"{name}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(y.tobytes())
    print(f"{name:12s} {rate:6d} Hz {len(y):6d} samples")


def main():
    vcsl, vsco = map(pathlib.Path, sys.argv[1:3])
    mem = vcsl / "Membranophones" / "Struck Membranophones"
    idi = vcsl / "Idiophones" / "Struck Idiophones"
    eth = vsco / "VSCO 1 Percussion" / "drums" / "other" / "ethnic"
    bas = vsco / "VSCO 1 Percussion" / "drums" / "bass"
    frame = lambda n: read(mem / "Frame Drum" / f"HDrum{n}_Sum.wav")
    dar = lambda n: read(mem / "Darbuka" / f"Darbuka_{n}.wav")
    for old in OUT.glob("*.wav"):
        old.unlink()
    # the zir of the southern ardah: a big barrel drum struck with sticks, let up to the 137 Hz measured on one,
    # over a bass drum's push. The smaller zir is the same one played faster
    for i, (a, b) in enumerate((("fff_1", "ff_1"), ("f_2", "f_1")), 1):
        big = play(read(eth / "giant" / "sticks" / f"EthnicLargeSticks_hit_{a}.wav"), 137 / 113)
        low = band(play(read(eth / "giant" / "mallet" / f"EthnicLargeMallet_hit_{b}.wav"), 137 / 131), hi=400)
        push = band(play(read(bas / f"bdrum_f_{i}.wav"), 68 / 100), hi=130)
        write(f"zir_{i}", shelf(mix(((big, 1.0, 0), (low, 0.35, 1), (push, 0.3, 2)), 0.42), 1200, 4), 16000, 0.42, 0.14)
    # the big low drum: a large frame drum let down to 76 Hz, a bass drum's push under it, a palm on top
    for i, (a, b, h) in enumerate((("L_Hit_v3_rr1", "bdrum_f_1", "hit_ff_1"), ("L_Hit_v3_rr2", "bdrum_f_2", "hit_ff_2")), 1):
        big = band(play(frame(a), 76 / 94), hi=900)
        push = band(play(read(bas / f"{b}.wav"), 76 / 100), hi=300)
        palm = band(play(read(eth / "giant" / "hand" / f"EthnicLargeHand_{h}.wav"), 0.8), lo=90)
        write(f"low_{i}", mix(((big, 1.0, 0), (push, 0.75, 1), (palm, 0.4, 0)), 0.62), 11025, 0.62, 0.2)
    # the one that answers: an open hand drum and a small frame drum, both at 152 Hz
    for i, (a, b) in enumerate((("3", "S_Hit_v3_rr2"), ("4", "S_Hit_v2_rr1")), 1):
        op = play(read(eth / "congo" / "open" / f"ethnicLowOpen_hit_f_{a}.wav"), 152 / 130)
        sm = play(frame(b), 152 / 132)
        write(f"mid_{i}", mix(((op, 1.0, 0), (sm, 0.55, 2)), 0.4), 16000, 0.4, 0.14)
    # the frame drums' low stroke, by two
    for i, (a, b) in enumerate((("L_Hit_v3_rr1", "L_HitMuted_v3_rr2"), ("L_Hit_v3_rr2", "L_HitMuted_v3_rr1")), 1):
        write(f"tar_dum_{i}", shelf(mix(((frame(a), 1.0, 0), (play(frame(b), 1.12), 0.7, 5)), 0.34), 1500, 2), 22050, 0.34, 0.12)
    # ... and their high one, by three: never together, never the same three
    hi = [play(shelf(frame(n), 2000, 7), r) for n, r in (("S_HitMuted_v3_rr1", 1.0), ("S_HitMuted_v3_rr2", 1.05), ("L_HitMuted_v3_rr1", 1.7),
                                                         ("L_HitMuted_v3_rr2", 1.85))]
    slap = [band(play(dar(n), 0.9), lo=350) for n in ("5_hit_vl2_rr1", "5_hit_vl2_rr2", "4_hit_vl2_rr1", "4_hit_vl2_rr2")]
    for i, (a, b, c, s, u, v) in enumerate(((0, 2, 1, 0, 4, 9), (1, 3, 0, 1, 6, 11), (2, 0, 3, 2, 3, 8), (3, 1, 2, 3, 7, 13)), 1):
        y = mix(((hi[a], 1.0, 0), (hi[b], 0.7, u), (hi[c], 0.5, v), (slap[s], 0.7, 1)), 0.24)
        write(f"tar_tak_{i}", shelf(dip(band(y, lo=170), 750, -7, 0.8), 6000, 5), 40000, 0.22, 0.09)
    # the tabla
    for i in (1, 2):
        write(f"tabla_dum_{i}", dip(dar(f"1_hit_vl2_rr{i}"), 800, -5, 1.0), 22050, 0.32, 0.12)
        write(f"tabla_tak_{i}", shelf(mix(((dar(f"4_hit_vl2_rr{i}"), 1.0, 0), (dar(f"2_hit_vl2_rr{i}"), 0.35, 0)), 0.2), 3000, 7), 40000, 0.18, 0.08)
        write(f"tabla_ka_{i}", shelf(dar(f"5_hit_vl2_rr{i}"), 3000, 3), 36000, 0.12, 0.05)
    # the claps: a row, and one pair of hands
    for i, (a, b) in enumerate(((1, 4), (2, 5), (3, 6)), 1):
        y = mix(((read(idi / "Claps" / f"Clap_rr{a}.wav"), 1.0, 0), (play(read(idi / "Claps" / f"Clap_rr{b}.wav"), 1.08), 0.6, 7)), 0.24)
        write(f"clap_{i}", shelf(dip(band(y, lo=300), 1000, -5, 0.8), 4000, 5), 40000, 0.22, 0.1)
    write("solo_1", band(read(idi / "Claps" / "SoloClap_vl3.wav"), lo=300), 36000, 0.14, 0.06)
    # the riq's jingles
    for i, f in enumerate(("Tambourine 2/Tamb2_Hit_v2_rr2_Mid", "Tambourine 1/Tamb1_Hit_v2_rr1_Mid"), 1):
        write(f"riq_{i}", shelf(band(read(idi / f"{f}.wav"), lo=2500), 9000, 5), 44100, 0.15, 0.08)


if __name__ == "__main__":
    main()
