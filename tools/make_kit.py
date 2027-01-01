# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy"]
# ///
# Turns assets/samples into game/riff_kit.bin, the one file the sound engine reads.
#   uv run tools/make_kit.py        (needs ffmpeg on PATH)
#
# Each note is made mono, trimmed to start on its attack, levelled, and stored
# with its *measured* pitch so the engine can play it exactly in tune.
import pathlib
import re
import struct
import subprocess

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "assets" / "samples"
RATE = 48000
SEMITONE = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}

# Instrument number, file pattern, seconds to keep, semitones to add to the name
# (VCSL names its mallets an octave low). Keep in step with rg_kit.h.
NOTES = [
    (1, "INSBassElectric_*_Finger_*", 2.5, 0),
    (2, "INSPiano_Vel02_*", 3.2, 0),
    (3, "INSPiano_Vel03_*", 3.2, 0),
    (4, "INSGuitarNylon_*", 2.5, 0),
    (5, "INSBassElectric_*_Pick_*", 2.0, 0),
    (6, "INSGuitarSteel_*", 2.5, 0),
    (7, "Marimba_*", 2.0, 12),
    (8, "Vibes_*", 3.5, 12),
]

# Hits, in the order of rg_kit_drum: microphones to mix, seconds to keep, semitones
# to retune (so pitched drums land on A, C, E or G), and whether the sound swells
# and should be cut to start just before its loudest moment.
def drum(name, close=None, seconds=1.0, tune=0.0, swell=False):
    return ([(f"oh_{name}", 0.5), (f"{close}_{name}", 1.0)] if close else [(name, 1.0)]), seconds, tune, swell


def hand(name, tune=0.0, swell=False):
    return drum(f"{name}_Overhead", tune=tune, swell=swell)


HITS = [
    drum("kick_snoff_vl3_rr1", "kickmic"), drum("kick_snoff_vl2_rr1", "kickmic"),
    drum("snare_center_vl26", "snaremic"), drum("snare_center_vl27", "snaremic"),
    drum("snare_center_vl4", "snaremic"), drum("snare_center_vl6", "snaremic"),
    drum("snare_crossstick_vl9", "snaremic"),
    drum("oh_hh_closed_vl3_rr1"), drum("oh_hh_closed_vl3_rr2"), drum("oh_hh_closed_vl2_rr1"), drum("oh_hh_closed_vl2_rr2"),
    drum("oh_hh_half_vl3_rr1"), drum("oh_hh_open_vl2_rr1", seconds=1.8), drum("oh_hh_pedal_vl2_rr1"),
    drum("oh_ride_ride_vl2_rr1", seconds=2.0), drum("oh_ride_ride_vl2_rr2", seconds=2.0), drum("oh_ride_bell_vl2_rr2", seconds=2.0),
    drum("oh_htom_center_vl9", tune=1.28), drum("oh_ltom_center_vl9", seconds=1.5, tune=-0.46),
    hand("LShaker_Shake1D_rr1", swell=True), hand("LShaker_Shake1D_rr2", swell=True),
    hand("LShaker_Shake1U_rr1", swell=True), hand("LShaker_Shake1U_rr2", swell=True),
    hand("Tamb1_Shake_rr1", swell=True), hand("Tamb1_Shake_rr2", swell=True),
    hand("Conga_22_HitN_51_100_rr1"), hand("Conga_22_HitN_51_100_rr2"), hand("Conga_17_HitHM1_1_70_rr1"),
    hand("Tumba_24_HitN_71_100_rr1", tune=-0.93),
    hand("BongoH_Hit1_v2_rr1", tune=-0.8), hand("BongoH_Hit1_v2_rr2", tune=-0.8), hand("BongoL_Hit1_v2_rr1", tune=0.17),
    drum("Clap_rr1", swell=True), drum("Clap_rr2", swell=True),
    drum("Cajon_hit1_f_rr1"), drum("Cajon_hit2_f_rr1"), drum("Cajon_hit3_mp_rr1"),
]


def decode(path, *filters):
    cmd = ["ffmpeg", "-v", "error", "-i", str(path), *filters, "-f", "f32le", "-ac", "1", "-ar", str(RATE), "-"]
    return np.frombuffer(subprocess.run(cmd, capture_output=True, check=True).stdout, np.float32).astype(np.float64)


def find(name):
    return next(p for p in SRC.rglob(name + ".*"))


def trim(x, seconds):
    start = max(0, int(np.argmax(np.abs(x) > np.abs(x).max() * 0.02)) - RATE // 1000)
    x = x[start:start + int(seconds * RATE)].copy()
    head, tail = RATE // 1000, min(len(x) // 3, RATE // 5)
    x[:head] *= np.linspace(0, 1, head)
    x[-tail:] *= np.linspace(1, 0, tail) ** 2
    return x


def from_the_swell(x):
    """A shake or clap is heard at its loudest moment, so start 12 ms before it."""
    start = max(0, int(np.argmax(np.abs(x))) - RATE * 12 // 1000)
    x = x[start:].copy()
    x[:RATE // 125] *= np.linspace(0, 1, RATE // 125) ** 2
    return x


def measured_pitch(x, midi, harmonics):
    """Nominal MIDI note plus the middle error among the given harmonics, so one odd harmonic is ignored."""
    f0 = 440 * 2 ** ((midi - 69) / 12)
    part = x[int(0.15 * RATE):int(1.35 * RATE)]
    spectrum = np.abs(np.fft.rfft(part * np.hanning(len(part)), 1 << 20))
    freq = np.fft.rfftfreq(1 << 20, 1 / RATE)
    errors = []
    for h in harmonics:
        near = np.flatnonzero(np.abs(freq / (f0 * h) - 1) < 0.03)
        k = near[np.argmax(spectrum[near])]
        errors.append(12 * np.log2(freq[k] / (f0 * h)))
    return midi + float(np.median(errors))


entries, audio, offset = [], [], 0


def add(instrument, label, pitch, x, loudness):
    global offset
    peak = np.abs(x).max()
    rms = np.sqrt(np.mean(x[:RATE // 2] ** 2))
    gain = peak * 0.1 / rms if loudness == "rms" else 1.0  # what brings the stored copy to a common level
    entries.append(struct.pack("<IIffII", instrument, label, pitch, gain, len(x), offset))
    audio.append(np.round(x / peak * 32767).astype("<i2").tobytes())
    offset += len(x)


for i, (mics, seconds, tune, swell) in enumerate(HITS):
    tracks = [(decode(find(name)), weight) for name, weight in mics]
    mix = np.zeros(max(len(t) for t, _ in tracks))
    for track, weight in tracks:
        mix[:len(track)] += weight * track / np.abs(track).max()
    add(0, i, tune, trim(from_the_swell(mix) if swell else mix, seconds), "peak")

for instrument, pattern, seconds, shift in NOTES:
    for path in sorted(SRC.rglob(pattern)):
        m = re.search(r"_([A-G])(\d)_", path.stem + "_")
        midi = 12 * (int(m[2]) + 1) + SEMITONE[m[1]] + shift
        # Mallet notes ring at the fundamental only; below it there is just room rumble.
        mallet = instrument >= 7
        rumble = ["-af", f"highpass=f={0.6 * 440 * 2 ** ((midi - 69) / 12):.1f}"] if mallet else []
        x = trim(decode(path, *rumble), seconds)
        pitch = measured_pitch(x, midi, (1,) if mallet else (1, 2, 3))
        add(instrument, midi, pitch, x, "rms")
        if abs(pitch - midi) > 0.1:
            print(f"{path.stem}: {100 * (pitch - midi):+.0f} cents, will be corrected")

out = ROOT / "game" / "riff_kit.bin"
out.write_bytes(b"RGK1" + struct.pack("<I", len(entries)) + b"".join(entries) + b"".join(audio))
print(f"{out.name}: {len(entries)} sounds, {out.stat().st_size / 1e6:.1f} MB")
