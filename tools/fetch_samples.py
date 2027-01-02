# Downloads the recordings Riff Graph uses, pinned to exact versions and checked
# against the checksums published with them. Standard library only.
#   python tools/fetch_samples.py
import hashlib
import json
import pathlib
import urllib.parse
import urllib.request
from concurrent.futures import ThreadPoolExecutor

HERE = pathlib.Path(__file__).resolve().parent.parent / "assets" / "samples"
META = ("facebookincubator/Meta-open-sound", "a35af6ccc89efbb119778d41d12db03ecafb3889")
KIT = ("sfzinstruments/virtuosity_drums", "9f04cf9a734527edfbb0a4eee1f674e45bbf71bc")
VCSL = ("sgossner/VCSL", "7f9e4b50cf48d03092cbcb8091c77bc67cd81409")
VSCO = ("sgossner/VSCO-2-CE", "52ceb8232052f43e60090dbdccc6eff7d0252ac2")
CELLO = ("sfzinstruments/karoryfer-bigcat.cello", "6fd75fbfc1dbb3109bf26220ba1adea46188a18b")

BASS = {"E": ["F1", "G1"], "A": ["A1", "C2", "D2"], "D": ["E2", "F2", "G2", "A2"]}
STEEL = {"LowE": ["F2", "G2"], "A": ["A2", "C3"], "D": ["D3", "E3", "F3"], "G": ["G3", "A3"],
         "B": ["C4", "D4"], "HighE": ["E4", "G4"]}
GUITAR_LOW = {"D": ["F3", "G3"], "G": ["A3", "C4"]}
GUITAR_HIGH = ["G4", "A4", "C5", "D5", "E5", "G5"]
PIANO_LOW = ["F1", "G1", "A1", "C2", "D2", "E2", "G2", "A2", "C3"]
PIANO = ["F3", "G3", "A3", "C4", "D4", "E4", "G4", "A4", "C5", "D5", "E5", "G5", "A5", "C6"]

KICKS = ["snoff_vl2_rr1", "snoff_vl3_rr1"]
SNARES = ["center_vl4", "center_vl6", "center_vl26", "center_vl27", "crossstick_vl9"]
OVERHEAD = {"hh": ["closed_vl2_rr1", "closed_vl2_rr2", "closed_vl3_rr1", "closed_vl3_rr2", "half_vl3_rr1", "open_vl2_rr1", "pedal_vl2_rr1"],
            "ride": ["ride_vl2_rr1", "ride_vl2_rr2", "bell_vl2_rr2"], "htom": ["center_vl9"], "ltom": ["center_vl9"]}
HANDS = ["shaker/LShaker_Shake1D_rr1", "shaker/LShaker_Shake1D_rr2", "shaker/LShaker_Shake1U_rr1", "shaker/LShaker_Shake1U_rr2",
         "tambourine/Tamb1_Shake_rr1", "tambourine/Tamb1_Shake_rr2",
         "claves/Claves1_Hit_v2_rr1", "claves/Claves1_Hit_v2_rr2", "cowbell/Cowbell1_Normal_v2_rr1", "cowbell/Cowbell1_Normal_v2_rr2",
         "guiro/Guiro_Fast_rr1", "guiro/Guiro_Med_rr1", "cabasa/Cabasa1_Rub_v1_rr1", "cabasa/Cabasa1_Rub_v1_rr2", "cabasa/Cabasa1_Rub_v2_rr1",
         "agogo/Agogo_High_v2_rr1", "agogo/Agogo_High_v2_rr2", "agogo/Agogo_Low_v2_rr1",
         "triangle/Triangle1_HitM_v1_rr1", "triangle/Triangle1_HitM_v1_rr2", "triangle/Triangle1_Hit_v1_rr1",
         "conga/Conga_22_HitN_51_100_rr1", "conga/Conga_22_HitN_51_100_rr2", "conga/Conga_17_HitHM1_1_70_rr1",
         "tumba/Tumba_24_HitN_71_100_rr1", "bongoh/BongoH_Hit1_v2_rr1", "bongoh/BongoH_Hit1_v2_rr2", "bongol/BongoL_Hit1_v2_rr1"]
HANDS = [f"{n}_Overhead" for n in HANDS] + ["woodblock/woodblock_hi_vl3_rr1", "woodblock/woodblock_hi_vl3_rr2",
         "woodblock/woodblock_lo_vl3_rr1", "woodblock/woodblock_lo_vl3_rr2", "timbales/timb13_vl2_rr1", "timbales/timb13_vl2_rr2", "timbales/timb14_vl2_rr1"]
STRUCK = "Idiophones/Struck Idiophones"
MALLETS = [f"{STRUCK}/Marimba/Marimba_hit_Outrigger_{n}_med_01.wav" for n in ("C2", "G2", "B2", "F3", "C4", "G4", "B4", "F5", "C6")]
MALLETS += [f"{STRUCK}/Vibraphone/Soft Mallets/Vibes_soft_{n}_v2_rr1_Main.wav" for n in ("C3", "E3", "G3", "B3", "D4", "F4", "A4", "C5", "E5")]
CLAPS = [f"{STRUCK}/Claps/Clap_rr{n}.wav" for n in (1, 2)]
CLAPS += [f"{STRUCK}/Cajon/Cajon_{n}_rr1.wav" for n in ("hit1_f", "hit2_f", "hit3_mp")]

CLAPS += [f"Membranophones/Struck Membranophones/{n}.wav" for n in ("Darbuka/Darbuka_1_hit_vl2_rr1", "Darbuka/Darbuka_2_hit_vl2_rr1",
          "Darbuka/Darbuka_3_hit_vl2_rr1", "Frame Drum/HDrumL_Hit_v2_rr1_Sum", "Frame Drum/HDrumS_Hit_v2_rr1_Sum", "Frame Drum/HDrumS_HitMuted_v2_rr1_Sum")]
TUNED = [f"Chordophones/Composite Chordophones/Concert Harp/KSHarp_{n}_mf1.wav" for n in ("G3", "B3", "D4", "F4", "A4", "C5", "E5", "G5", "B5")]
TUNED += [f"Idiophones/Plucked Idiophones/Nyunga Nyunga, Mozambique, Low F/Mbira2_Normal_MainSpirit_{n}_vl3_rr{r}.wav" for n, r in (
          ("F2_k11", 2), ("A2_k9", 2), ("C3_k15", 3), ("E3_k7", 2), ("G3_k3", 2), ("A3_k1", 2), ("C4_k6", 2), ("D4_k4", 2), ("E4_k2", 2))]
TUNED += [f"Aerophones/Free Aerophones/Harmonica-Hohner-Special20-C/Sustains/Vib/Hohner-Special20_Vib_{n}.wav" for n in ("C3", "E3", "G3", "C4", "E4", "G4", "C5")]
TUNED += [f"Aerophones/Edge-blown Aerophones/Renaissance Organ/8'/RenOrgan_8foot_Room_{n}_rr1.wav" for n in ("F#2", "A#2", "D3", "F#3", "A#3")]
TUNED += [f"{STRUCK}/Glockenspiel/glock_soft_{n}_01.wav" for n in ("G4", "G5", "C6")] + [f"{STRUCK}/Glockenspiel/glock_soft_C5_02.wav"]
TUNED += [f"Chordophones/Zithers/Dan Tranh/Normal/{n}_mf_1.wav" for n in ("B1", "D#2", "G#2", "C#3", "D#3", "G#3", "C#4", "D#4", "G#4")]
TUNED += [f"{STRUCK}/Slit Drum/LogDrum{n}_rr1_Sum.wav" for n in ("Hi_MedM_v2", "Hi_MedM_v3", "Lo_MedM_v2")]
TUNED += [f"{STRUCK}/Balafon/Traditional Mallet/EthnicXylo_tradM_{n}_vl2_rr1_Mid.wav" for n in ("C#3", "F3", "C4", "F4", "C5")]

BOWED = [f"Strings/Solo Violin/Arco Vib/LLVln_ArcoVib_{n}_f.wav" for n in ("G3", "C4", "E4", "G4", "A4", "C5", "E5", "G5")]
BOWED += [f"Strings/Solo Violin/Pizz/LLVln_Pizz_{n}_f_RR1.wav" for n in ("G3", "A3", "C4", "E4", "G4", "A4", "C5", "E5", "G5")]
BOWED += [f"Strings/Violin Section/susVib/VlnEns_susVib_{n}_v1.wav" for n in ("G2", "B2", "D3", "A3", "C4")]
BOWED += [f"Strings/Violin Section/Pizz/VlnEns_Pizz_{n}_v2_rr1.wav" for n in ("G2", "A2", "D3", "A3", "C4", "E4", "G4")]
BOWED += [f"Strings/Viola Section/susvib/ViolaEns_susvib_{n}_v1_1.wav" for n in ("C2", "E2", "G2")]
BOWED += [f"Strings/Viola Section/pizz/ViolaEns_pizz_{n}_v2_rr1.wav" for n in ("C2", "E2", "G2", "A3", "C4")]
BOWED += [f"Strings/Cello Section/susvib/susvib_{n}_v1_1.wav" for n in ("C1", "F2", "A2")]
BOWED += [f"Strings/Cello Section/pizzT/pizzT_{n}_v2_RR1.wav" for n in ("C1", "E1", "G1", "C3", "F2", "A2")]
BOWED += [f"Strings/Solo Contrabass/Pizz/BKCtbss_Pizz_{n}_rr1.wav" for n in ("E0_v3", "G0_v3", "A#0_v3", "D1_v1", "F#1_v1", "A1_v1")]
WOODWIND = [f"Woodwinds/Flute/susvib/LDFlute_susvib_{n}_v1_1.wav" for n in ("E3", "A3", "C4", "E4")]
WOODWIND += [f"Woodwinds/Clarinet/susLong/DCClar_susLong_{n}_v2_rr1_sum.wav" for n in ("F2", "A#2", "D3", "F3", "A#3")]
WOODWIND += [f"Woodwinds/Oboe/Vib/Oboe_Vib_{n}_v3_Main.wav" for n in ("A#2", "D3", "F3", "A#3", "D4")]
WOODWIND += [f"Woodwinds/Bassoon/stac/PSBassoon_{n}_v2_rr1.wav" for n in ("F1", "A1", "C2", "E2", "G2", "A2", "C3", "E3")]
SOLO_CELLO = [f"Samples/sus/{n}_mf_d.wav" for n in ("C1", "Eb1", "Gb1", "A1", "C2", "Eb2", "Gb2", "A2", "C3", "Eb3", "Gb3", "A3")]
SOLO_CELLO += [f"Samples/pizzcato/{n}_1.wav" for n in ("C1", "Eb1", "Gb1", "A1", "C2", "Eb2", "Gb2", "A2", "C3")]


def get(repo, path):
    url = f"https://raw.githubusercontent.com/{repo[0]}/{repo[1]}/{urllib.parse.quote(path)}"
    with urllib.request.urlopen(url, timeout=60) as r:
        return r.read()


def meta(instrument, names):
    base = f"systems/instruments/{instrument}"
    sums = {}
    for line in get(META, f"{base}/SHA256SUMS").decode().splitlines():
        digest, name = line.split(maxsplit=1)
        sums[name.lstrip("*").split("/")[-1]] = digest
    return [(META, f"{base}/ogg/{n}", sums[n], "sha256") for n in names]


def from_tree(repo, paths):
    url = f"https://api.github.com/repos/{repo[0]}/git/trees/{repo[1]}?recursive=1"
    with urllib.request.urlopen(url, timeout=60) as r:
        tree = {x["path"]: x["sha"] for x in json.load(r)["tree"]}
    missing = [p for p in paths if p not in tree]
    if missing:
        raise SystemExit(f"Not in {repo[0]}: {missing}")
    return [(repo, p, tree[p], "git") for p in paths]


def fetch(job):
    repo, path, digest, kind = job
    out = HERE / repo[0].split("/")[1] / pathlib.PurePosixPath(path).name
    data = out.read_bytes() if out.exists() else get(repo, path)
    actual = hashlib.sha256(data).hexdigest() if kind == "sha256" else hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
    if actual != digest:
        raise SystemExit(f"Checksum mismatch: {path}")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(data)
    return repo[0], len(data)


if __name__ == "__main__":
    jobs = meta("meta-electric-bass", [f"INSBassElectric_String{s}_{how}_{n}_01.ogg" for how in ("Finger", "Pick", "Vintage")
                                         for s, ns in BASS.items() for n in ns])
    jobs += meta("meta-nylon-guitar", [f"INSGuitarNylon_String{s}_Vel01Finger_{n}_01.ogg" for s, ns in GUITAR_LOW.items() for n in ns]
                 + [f"INSGuitarNylon_StringHighE_Vel02Pick_{n}_01.ogg" for n in GUITAR_HIGH])
    jobs += meta("meta-steel-guitar", [f"INSGuitarSteel_String{s}_Vel02_{n}_01.ogg" for s, ns in STEEL.items() for n in ns])
    jobs += meta("meta-piano", [f"INSPiano_Vel{v}_{n}_01.ogg" for v in ("02", "03") for n in PIANO]
                 + [f"INSPiano_Vel03_{n}_01.ogg" for n in PIANO_LOW])
    drums = [f"Samples/{mic}/kick/{mic}_kick_{n}.flac" for mic in ("kickmic", "oh") for n in KICKS]
    drums += [f"Samples/{mic}/snare/{mic}_snare_{n}.flac" for mic in ("snaremic", "oh") for n in SNARES]
    drums += [f"Samples/oh/{d}/oh_{d}_{n}.flac" for d, ns in OVERHEAD.items() for n in ns]
    drums += [f"Samples/perc/oh/{n}.wav" for n in HANDS]
    jobs += from_tree(KIT, drums) + from_tree(VCSL, MALLETS + CLAPS + TUNED)
    jobs += from_tree(VSCO, BOWED + WOODWIND) + from_tree(CELLO, SOLO_CELLO)
    with ThreadPoolExecutor(8) as pool:
        done = list(pool.map(fetch, jobs))
    for repo in sorted({r for r, _ in done}):
        sizes = [n for r, n in done if r == repo]
        print(f"{repo}: {len(sizes)} files, {sum(sizes) / 1e6:.1f} MB, all checksums match")
