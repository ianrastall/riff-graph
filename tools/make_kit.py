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
from concurrent.futures import ThreadPoolExecutor

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "assets" / "samples"
RATE = 48000
SEMITONE = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}

# Instrument number, file pattern, seconds to keep, semitones to add to the name
# (VCSL names much of its collection an octave low), and how it sounds if not like
# a string. Keep in step with rg_kit.h.
#   bar     rings at the fundamental only; below it there is just room rumble
#   tongue  the same, but tuned by its maker, up to a semitone from the name
#   dry     a bar that dies away at once
#   blown   swells, so it starts once it can be heard properly
#   bowed   swells slowly, so it starts later still and is levelled by its full strength
NOTES = [
    (1, "INSBassElectric_*_Finger_*", 2.5, 0),
    (2, "INSPiano_Vel02_*", 3.2, 0),
    (3, "INSPiano_Vel03_*", 3.2, 0),
    (4, "INSGuitarNylon_*", 2.5, 0),
    (5, "INSBassElectric_*_Pick_*", 2.0, 0),
    (6, "INSGuitarSteel_*", 2.5, 0),
    (7, "Marimba_*", 2.0, 12, "bar"),
    (8, "Vibes_*", 3.5, 12, "bar"),
    (9, "INSBassElectric_*_Vintage_*", 2.5, 0),
    (10, "KSHarp_*", 2.8, 0),
    (11, "Mbira2_*", 2.0, 12, "tongue"),
    (12, "Hohner-Special20_Vib_*", 2.0, 12, "blown"),
    (13, "RenOrgan_8foot_*", 2.8, 12, "blown"),
    (14, "glock_soft_*", 2.5, 12, "bar"),
    (15, "EthnicXylo_tradM_*", 1.1, 12, "dry"),
    (16, "LLVln_ArcoVib_*", 3.0, 0, "bowed"),
    (17, "LLVln_Pizz_*", 1.5, 0),
    (18, "karoryfer-bigcat.cello/*_mf_d.*", 3.0, 12, "bowed"),
    (19, "karoryfer-bigcat.cello/*_1.*", 2.0, 12),
    (20, "VlnEns_susVib_*", 3.0, 12, "bowed"), # one large string section from three
    (20, "ViolaEns_susvib_*", 3.0, 12, "bowed"),
    (20, "susvib_*", 3.0, 12, "bowed"),
    (21, "VlnEns_Pizz_*", 1.5, 12),
    (21, "ViolaEns_pizz_*", 1.5, 12),
    (21, "pizzT_*", 1.5, 12),
    (22, "BKCtbss_Pizz_*", 2.0, 12),
    (23, "LDFlute_susvib_*", 3.0, 12, "blown"),
    (24, "DCClar_susLong_*", 3.0, 12, "blown"),
    (25, "Oboe_Vib_*", 3.0, 12, "blown"),
    (26, "PSBassoon_*", 0.9, 12),
    (27, "VCSL/[A-G]*_mf_1.*", 2.5, 12),
]

# Hits, in the order of rg_kit_drum: microphones to mix, seconds to keep, semitones
# to retune (so pitched drums land on A, C, E or G), whether the sound swells and
# should be cut to start just before its loudest moment, and the Hz below which
# there is only rumble.
def drum(name, close=None, seconds=1.0, tune=0.0, swell=False, rumble=0):
    return ([(f"oh_{name}", 0.5), (f"{close}_{name}", 1.0)] if close else [(name, 1.0)]), seconds, tune, swell, rumble


def hand(name, tune=0.0, swell=False, seconds=1.0, rumble=0):
    return drum(f"{name}_Overhead", seconds=seconds, tune=tune, swell=swell, rumble=rumble)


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
    drum("woodblock_hi_vl3_rr1", seconds=0.4, tune=1.97, rumble=300), drum("woodblock_hi_vl3_rr2", seconds=0.4, tune=1.96, rumble=300),
    drum("woodblock_lo_vl3_rr1", seconds=0.4, tune=-1.03, rumble=300), drum("woodblock_lo_vl3_rr2", seconds=0.4, tune=-1.04, rumble=300),
    hand("Claves1_Hit_v2_rr1", seconds=0.5, tune=-0.9), hand("Claves1_Hit_v2_rr2", seconds=0.5, tune=-0.9),
    hand("Cowbell1_Normal_v2_rr1", seconds=0.6, tune=-0.91), hand("Cowbell1_Normal_v2_rr2", seconds=0.6, tune=-0.89),
    hand("Guiro_Fast_rr1", seconds=0.5, rumble=150), hand("Guiro_Med_rr1", rumble=150),
    hand("Cabasa1_Rub_v1_rr1", seconds=0.5, swell=True, rumble=300), hand("Cabasa1_Rub_v1_rr2", seconds=0.5, swell=True, rumble=300),
    hand("Cabasa1_Rub_v2_rr1", seconds=0.5, swell=True, rumble=300),
    hand("Agogo_High_v2_rr1", seconds=0.8, tune=0.67), hand("Agogo_High_v2_rr2", seconds=0.8, tune=0.92), hand("Agogo_Low_v2_rr1", seconds=1.2),
    hand("Triangle1_HitM_v1_rr1", seconds=0.5, rumble=500), hand("Triangle1_HitM_v1_rr2", seconds=0.5, rumble=500),
    hand("Triangle1_Hit_v1_rr1", seconds=2.5, rumble=500),
    drum("timb13_vl2_rr1", tune=-1.0), drum("timb13_vl2_rr2", tune=-1.0), drum("timb14_vl2_rr1", tune=-1.01),
    drum("Darbuka_1_hit_vl2_rr1", tune=-1.63), drum("Darbuka_2_hit_vl2_rr1", seconds=0.5), drum("Darbuka_3_hit_vl2_rr1", seconds=0.5),
    drum("HDrumL_Hit_v2_rr1_Sum", seconds=1.6, tune=0.27), drum("HDrumS_Hit_v2_rr1_Sum", seconds=1.4, tune=0.03),
    drum("HDrumS_HitMuted_v2_rr1_Sum", seconds=0.5, tune=-1.8),
    drum("LogDrumHi_MedM_v3_rr1_Sum", tune=0.95), drum("LogDrumHi_MedM_v2_rr1_Sum", tune=0.9), drum("LogDrumLo_MedM_v2_rr1_Sum", tune=0.25),
]


def decode(path, *filters):
    cmd = ["ffmpeg", "-v", "error", "-i", str(path), *filters, "-f", "f32le", "-ac", "1", "-ar", str(RATE), "-"]
    return np.frombuffer(subprocess.run(cmd, capture_output=True, check=True).stdout, np.float32).astype(np.float64)


def highpass(hz):
    return ["-af", f"highpass=f={hz:.1f}"] if hz else []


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


def from_the_breath(x, part=0.25, rise=0.0125):
    """A reed, pipe or bow takes a moment to speak: start where it reaches a part of its usual strength."""
    loud = np.sqrt(np.convolve(x ** 2, np.ones(RATE // 50) / (RATE // 50), "same"))
    usual = np.median(loud[RATE // 3:2 * RATE])
    x = x[int(np.argmax(loud > usual * part)):].copy()
    rise = int(rise * RATE)
    x[:rise] *= np.linspace(0, 1, rise)
    return x


def measured_pitch(x, midi, harmonics, reach=0.03):
    """Nominal MIDI note plus the middle error among the given harmonics, so one odd harmonic is ignored."""
    f0 = 440 * 2 ** ((midi - 69) / 12)
    part = x[int(0.15 * RATE):int(1.35 * RATE)]
    spectrum = np.abs(np.fft.rfft(part * np.hanning(len(part)), 1 << 20))
    freq = np.fft.rfftfreq(1 << 20, 1 / RATE)
    errors = []
    for h in harmonics:
        near = np.flatnonzero(np.abs(freq / (f0 * h) - 1) < reach)
        k = near[np.argmax(spectrum[near])]
        errors.append(12 * np.log2(freq[k] / (f0 * h)))
    return midi + float(np.median(errors))


entries, audio, offset = [], [], 0


def add(instrument, label, pitch, x, heard):
    global offset
    peak = np.abs(x).max()
    # What brings the stored copy to a common level, judged by its first `heard` seconds.
    gain = peak * 0.1 / np.sqrt(np.mean(x[:int(heard * RATE)] ** 2)) if heard else 1.0
    entries.append(struct.pack("<IIffII", instrument, label, pitch, gain, len(x), offset))
    audio.append(np.round(x / peak * 32767).astype("<i2").tobytes())
    offset += len(x)


def make_hit(job):
    i, (mics, seconds, tune, swell, rumble) = job
    tracks = [(decode(find(name), *highpass(rumble)), weight) for name, weight in mics]
    mix = np.zeros(max(len(t) for t, _ in tracks))
    for track, weight in tracks:
        mix[:len(track)] += weight * track / np.abs(track).max()
    return 0, i, tune, trim(from_the_swell(mix) if swell else mix, seconds), 0


def make_note(job):
    path, instrument, seconds, shift, kind = job
    m = re.search(r"_([A-G])([#b]?)(\d)_", f"_{path.stem}_")
    midi = 12 * (int(m[3]) + 1) + SEMITONE[m[1]] + {"": 0, "#": 1, "b": -1}[m[2]] + shift
    struck = kind in (["bar"], ["tongue"], ["dry"])
    x = decode(path, *highpass(0.6 * 440 * 2 ** ((midi - 69) / 12) if struck else 0))
    if kind == ["blown"]:
        x = from_the_breath(x)
    elif kind == ["bowed"]:
        x = from_the_breath(x, 0.5, 0.05)
    x = trim(x, seconds)
    pitch = measured_pitch(x, midi, (1,) if struck else (1, 2, 3), 0.065 if kind == ["tongue"] else 0.03)
    if abs(pitch - midi) > 0.1:
        print(f"{path.stem}: {100 * (pitch - midi):+.0f} cents, will be corrected")
    return instrument, midi, pitch, x, {"tongue": 0.15, "dry": 0.15, "bowed": 1.5}.get("".join(kind), 0.5)


notes = [(path, instrument, seconds, shift, kind) for instrument, pattern, seconds, shift, *kind in NOTES
         for path in sorted(SRC.rglob(pattern))]
with ThreadPoolExecutor(8) as pool:  # the order stays, so the same recordings always give the same file
    for sound in [*pool.map(make_hit, enumerate(HITS)), *pool.map(make_note, notes)]:
        add(*sound)

out = ROOT / "game" / "riff_kit.bin"
out.write_bytes(b"RGK1" + struct.pack("<I", len(entries)) + b"".join(entries) + b"".join(audio))
print(f"{out.name}: {len(entries)} sounds, {out.stat().st_size / 1e6:.1f} MB")
