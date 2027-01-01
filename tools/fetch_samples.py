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

BASS = {"E": ["F1", "G1"], "A": ["A1", "C2", "D2"], "D": ["E2", "F2", "G2", "A2"]}
STEEL = {"LowE": ["F2", "G2"], "A": ["A2", "C3"], "D": ["D3", "E3", "F3"], "G": ["G3", "A3"],
         "B": ["C4", "D4"], "HighE": ["E4", "G4"]}
GUITAR_LOW = {"D": ["F3", "G3"], "G": ["A3", "C4"]}
GUITAR_HIGH = ["G4", "A4", "C5", "D5", "E5", "G5"]
PIANO = ["F3", "G3", "A3", "C4", "D4", "E4", "G4", "A4", "C5", "D5", "E5", "G5", "A5", "C6"]

KICKS = ["snoff_vl2_rr1", "snoff_vl3_rr1"]
SNARES = ["center_vl4", "center_vl6", "center_vl26", "center_vl27", "crossstick_vl9"]
OVERHEAD = {"hh": ["closed_vl2_rr1", "closed_vl2_rr2", "closed_vl3_rr1", "closed_vl3_rr2", "half_vl3_rr1", "open_vl2_rr1", "pedal_vl2_rr1"],
            "ride": ["ride_vl2_rr1", "ride_vl2_rr2", "bell_vl2_rr2"], "htom": ["center_vl9"], "ltom": ["center_vl9"]}
HANDS = ["shaker/LShaker_Shake1D_rr1", "shaker/LShaker_Shake1D_rr2", "shaker/LShaker_Shake1U_rr1", "shaker/LShaker_Shake1U_rr2",
         "tambourine/Tamb1_Shake_rr1", "tambourine/Tamb1_Shake_rr2",
         "conga/Conga_22_HitN_51_100_rr1", "conga/Conga_22_HitN_51_100_rr2", "conga/Conga_17_HitHM1_1_70_rr1",
         "tumba/Tumba_24_HitN_71_100_rr1", "bongoh/BongoH_Hit1_v2_rr1", "bongoh/BongoH_Hit1_v2_rr2", "bongol/BongoL_Hit1_v2_rr1"]
STRUCK = "Idiophones/Struck Idiophones"
MALLETS = [f"{STRUCK}/Marimba/Marimba_hit_Outrigger_{n}_med_01.wav" for n in ("C2", "G2", "B2", "F3", "C4", "G4", "B4", "F5", "C6")]
MALLETS += [f"{STRUCK}/Vibraphone/Soft Mallets/Vibes_soft_{n}_v2_rr1_Main.wav" for n in ("C3", "E3", "G3", "B3", "D4", "F4", "A4", "C5", "E5")]
CLAPS = [f"{STRUCK}/Claps/Clap_rr{n}.wav" for n in (1, 2)]
CLAPS += [f"{STRUCK}/Cajon/Cajon_{n}_rr1.wav" for n in ("hit1_f", "hit2_f", "hit3_mp")]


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
    jobs = meta("meta-electric-bass", [f"INSBassElectric_String{s}_{how}_{n}_01.ogg" for how in ("Finger", "Pick")
                                         for s, ns in BASS.items() for n in ns])
    jobs += meta("meta-nylon-guitar", [f"INSGuitarNylon_String{s}_Vel01Finger_{n}_01.ogg" for s, ns in GUITAR_LOW.items() for n in ns]
                 + [f"INSGuitarNylon_StringHighE_Vel02Pick_{n}_01.ogg" for n in GUITAR_HIGH])
    jobs += meta("meta-steel-guitar", [f"INSGuitarSteel_String{s}_Vel02_{n}_01.ogg" for s, ns in STEEL.items() for n in ns])
    jobs += meta("meta-piano", [f"INSPiano_Vel{v}_{n}_01.ogg" for v in ("02", "03") for n in PIANO])
    drums = [f"Samples/{mic}/kick/{mic}_kick_{n}.flac" for mic in ("kickmic", "oh") for n in KICKS]
    drums += [f"Samples/{mic}/snare/{mic}_snare_{n}.flac" for mic in ("snaremic", "oh") for n in SNARES]
    drums += [f"Samples/oh/{d}/oh_{d}_{n}.flac" for d, ns in OVERHEAD.items() for n in ns]
    drums += [f"Samples/perc/oh/{n}_Overhead.wav" for n in HANDS]
    jobs += from_tree(KIT, drums) + from_tree(VCSL, MALLETS + CLAPS)
    with ThreadPoolExecutor(8) as pool:
        done = list(pool.map(fetch, jobs))
    for repo in sorted({r for r, _ in done}):
        sizes = [n for r, n in done if r == repo]
        print(f"{repo}: {len(sizes)} files, {sum(sizes) / 1e6:.1f} MB, all checksums match")
