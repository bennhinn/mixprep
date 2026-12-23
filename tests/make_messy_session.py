#!/usr/bin/env python3
"""Writes a folder of generated stems with known problems, for trying the scanner by hand.

    python3 tests/make_messy_session.py <new folder>
Needs numpy. Uses ffmpeg, if present, for the FLAC and M4A files."""
import pathlib, shutil, struct, subprocess, sys
import numpy as np

out = pathlib.Path(sys.argv[1])
out.mkdir(parents=True)          # refuses to write into an existing folder
SR, SECS = 48000, 8
rng = np.random.default_rng(1)
t = np.arange(SR * SECS) / SR

def tone(f, a=0.4, n=t): return a * np.sin(2 * np.pi * f * n)
def noise(a=0.2): return a * rng.uniform(-1, 1, len(t))

def save(name, *ch, sr=SR, bits=24):
    x = np.stack(ch, 1)
    if bits == 32: tag, raw = 3, x.astype("<f4").tobytes()
    else:
        tag, full = 1, 2 ** (bits - 1)
        i = np.clip(np.round(x * full), -full, full - 1).astype("<i4")
        raw = i.astype("<i2").tobytes() if bits == 16 else i.view("u1").reshape(-1, 4)[:, :3].tobytes()
    align = x.shape[1] * bits // 8
    p = out / name
    p.parent.mkdir(exist_ok=True)
    p.write_bytes(b"RIFF" + struct.pack("<I", 36 + len(raw)) + b"WAVEfmt " +
        struct.pack("<IHHIIHH", 16, tag, x.shape[1], sr, sr * align, align, bits) +
        b"data" + struct.pack("<I", len(raw)) + raw)

P = "01 Midnight Run - "
save(P + "KIK_in_03.wav", tone(50))
save(P + "kickout.wav", tone(50, 2.0))                          # clipped
save(P + "SnareTop 120bpm.wav", noise())
save(P + "OH L.wav", noise()); save(P + "OH R.wav", noise())
save(P + "Tom1.wav", tone(110)); save(P + "Tom2.wav", tone(90))
save(P + "808.wav", tone(40, 1.0))                              # full scale but clean
save(P + "Bass DI.wav", tone(80) + 0.03)                        # DC offset
save(P + "Gtr 1.wav", tone(330), tone(330))                     # fake stereo
save(P + "Gtr 2.wav", noise(), noise())
g = noise()
save(P + "EGTR Dbl.wav", g); save(P + "egtr dbl copy.wav", g)   # duplicate
save(P + "Rhodes.wav", noise(), 0 * t)                          # one side only
save(P + "LeadVox_01.wav", tone(220, 1.6), bits=32)             # float over 0 dBFS
save(P + "BVs.wav", tone(440), tone(442), sr=44100)             # other rate, so other length
save(P + "Vox Reverb.wav", noise(), noise())
save(P + "Smack.wav", noise()[:SR * 3])                         # unsorted, short
save(P + "Shaker.wav", 0 * t)                                   # silent
save("Drums/" + P + "Room.wav", noise(), noise())
(out / (P + "Pad.wav")).write_bytes(b"RIFF broken")
(out / (P + "Strings.wav")).write_bytes(b"")
(out / ("._" + P + "Pad.wav")).write_bytes(b"mac metadata")
(out / "notes.txt").write_text("tempo 120")
whole = (out / (P + "Gtr 2.wav")).read_bytes()
(out / (P + "Piano.wav")).write_bytes(whole[:len(whole) // 2])  # cut off mid-file
if shutil.which("ffmpeg"):
    src = str(out / (P + "Tom1.wav"))
    for n in ("Organ.flac", "Banjo.m4a"):
        subprocess.run(["ffmpeg", "-v", "error", "-i", src, "-af", "volume=0.5", str(out / (P + n))], check=True)
