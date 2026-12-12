#!/usr/bin/env python3
"""Build every effect in effects/ into a module file and write the library's index.

    build_index.py [--out dist] [--channel beta|stable] [--base-url URL] [--firmware DIR] [--previous INDEX]
                   [--only ID ...] [--empty]

For each effects/<id>/effect.h it runs the firmware's tools/osfx.py build (which checks the module in the emulator
of the pedal's processor and measures its cost), plays a test recording through it (tools/test_signal.py) and checks
the result, then writes dist/<id>-<version>.osfx and dist/index.json. Any effect that fails a check fails the run.

The firmware is the open-stomp-firmware checkout at the ref in FIRMWARE_REF: cloned into .firmware/ unless --firmware
names one. Building needs the firmware's toolchain: when it isn't on PATH, this script runs itself again inside
`nix develop <firmware>/firmware`.

--previous INDEX (a file or URL; one that can't be read is skipped with a warning): an effect whose source changed
since that index must have a higher version, or the pedal and the Manager would take the new build for the old one.
--empty writes an index with no effects (the stable channel before the first release).
"""
import argparse
import hashlib
import importlib.util
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.request

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
FIRMWARE_REPO = "https://github.com/JackMechem/open-stomp-firmware"

# Index format. Raise it only for changes older Managers can't read; adding fields doesn't need it.
INDEX_FORMAT = 1

# The most a module may cost, in instructions per 32-sample block (as osfx.py build measures it; a stereo effect
# also as a stereo block). The firmware's own effects measure 2,400 (Chorus) to 34,400 (Rodent, an op-amp drive
# oversampled 4x): 40,000 lets an effect as heavy as the heaviest built-in one in, with a little room, and keeps any
# one effect under about a sixth of the pedal's DSP (about 2,700 instructions per 1 %).
MAX_COST = 40_000

# A place in the pedal's module store holds 32 KB, less its 64-byte record (fxlist max=).
MAX_SIZE = 32768 - 64

# The first firmware release that loads each module format and ABI (osfx_abi.h OSFX_FORMAT, OSFX_ABI).
FIRST_FIRMWARE = {(2, 2): ("1.1.0-beta.1", 82)}

KINDS = ["drive", "mod", "delay", "reverb", "other"]                 # os::Kind, in the header's order
UNITS = ["", "%", "dB", "Hz", "ms", "cents", "semitones", "ratio", "list"]
ID_RE = re.compile(r"[a-z0-9][a-z0-9._-]*\Z")
RESERVED = ("os.", "sdk.")                                          # the firmware's own effects

# The test recording: peaks at -6 dBFS. At its default settings an effect must stay under +6 dBFS (12 dB louder than
# what goes in means a gain that runs away) and above -60 dBFS RMS (silence means it's broken).
MAX_PEAK_DB = 6.0
MIN_RMS_DB = -60.0


def die(msg):
    sys.exit(f"build_index: {msg}")


def warn(msg):
    print(f"build_index: warning: {msg}", file=sys.stderr)


# ------------------------------------------------------------------------------------------------ the firmware
def firmware_ref():
    ref = open(os.path.join(ROOT, "FIRMWARE_REF")).read().strip()
    if not ref or ref.startswith("-") or not re.match(r"[A-Za-z0-9._/-]+\Z", ref):
        die(f"FIRMWARE_REF: '{ref}' isn't a tag, branch or commit")
    return ref


def firmware_checkout(given):
    """the firmware checkout to build with: --firmware, else .firmware/ at FIRMWARE_REF (cloned or moved there)"""
    ref = firmware_ref()
    if given:
        fw = os.path.abspath(given)
        if not os.path.isfile(os.path.join(fw, "tools", "osfx.py")):
            die(f"{fw}: not an open-stomp-firmware checkout (no tools/osfx.py)")
        stamp = os.path.join(fw, ".git", "osfx-ref")
        pinned = os.path.isfile(stamp) and open(stamp).read().strip() == ref
        head = git(fw, "rev-parse", "HEAD", check=False)
        if not pinned and head != git(fw, "rev-parse", "-q", "--verify", ref + "^{commit}", check=False):
            warn(f"{fw} is at {git(fw, 'describe', '--tags', '--always', check=False) or head}, FIRMWARE_REF says {ref}: "
                 f"CI builds with {ref}")
        return fw
    fw = os.path.join(ROOT, ".firmware")
    if not os.path.isdir(os.path.join(fw, ".git")):
        print(f"build_index: cloning open-stomp-firmware {ref} into .firmware/", file=sys.stderr)
        subprocess.run(["git", "init", "-q", fw], check=True)
        subprocess.run(["git", "-C", fw, "remote", "add", "origin", FIRMWARE_REPO], check=True)
    stamp = os.path.join(fw, ".git", "osfx-ref")                # (the ref checked out last)
    if not os.path.isfile(stamp) or open(stamp).read().strip() != ref:
        subprocess.run(["git", "-C", fw, "fetch", "-q", "--depth", "1", "origin", ref], check=True)
        subprocess.run(["git", "-C", fw, "checkout", "-q", "--detach", "FETCH_HEAD"], check=True)
        open(stamp, "w").write(ref + "\n")
    return fw


def git(d, *args, check=True):
    r = subprocess.run(["git", "-C", d, *args], capture_output=True, text=True)
    if r.returncode and check:
        die(f"git {' '.join(args)}: {r.stderr.strip()}")
    return r.stdout.strip() if not r.returncode else ""


def have_toolchain():
    if not shutil.which("arm-none-eabi-g++") or not shutil.which("make"):
        return False
    return all(importlib.util.find_spec(m) for m in ("numpy", "soundfile", "unicorn", "elftools"))


def in_toolchain(fw):
    """run this script again inside the firmware's nix shell, unless the toolchain is here already"""
    if have_toolchain():
        return
    if os.environ.get("OSFX_IN_TOOLCHAIN"):
        die("the firmware's toolchain isn't on PATH even inside its nix shell")
    if not shutil.which("nix"):
        die("the firmware's toolchain (arm-none-eabi-g++, Python with numpy, soundfile, unicorn, pyelftools) isn't "
            "on PATH, and there's no nix to get it: run inside `nix develop <firmware>/firmware`")
    env = dict(os.environ, OSFX_IN_TOOLCHAIN="1")
    args = [a for a in sys.argv[1:]]
    if "--firmware" not in args:
        args += ["--firmware", fw]
    cmd = ["nix", "develop", os.path.join(fw, "firmware"), "--command", "python3", "-I", os.path.abspath(__file__), *args]
    sys.exit(subprocess.run(cmd, env=env).returncode)


# ------------------------------------------------------------------------------------------------ module files
def read_module(f):
    """a .osfx file's header and knobs (osfx_abi.h, format 2)"""
    if len(f) < 128 or struct.unpack_from("<I", f, 0)[0] != 0x5846534F:
        raise ValueError("not a module file")
    (magic, fmt, abi, size, crc, code, data, bss, entry, nrel, stack, arena, cost, flags, kind, nk, nlab, _,
     name, ident, author, version, _, _) = struct.unpack_from("<IHHIIIIIIIIIIIBBBB24s24s16sHHI", f)
    z = lambda b: b.rstrip(b"\0").decode("utf-8", "replace")
    knobs = []
    for j in range(nk):
        kname, lo, hi, de, unit, taper, kl, _ = struct.unpack_from("<16sfffBBBB", f, 128 + 32 * j)
        knobs.append({"name": z(kname), "unit": UNITS[unit] if unit < len(UNITS) else ""})
    return dict(format=fmt, abi=abi, size=size, cost=cost, flags=flags, kind=kind, name=z(name), id=z(ident),
                author=z(author), version=version, stack=stack, arena=arena, knobs=knobs)


def description(readme):
    """the first paragraph after the README's title"""
    text = open(readme, encoding="utf-8").read()
    paras = [p.strip() for p in re.split(r"\n\s*\n", text) if p.strip()]
    if not paras or not paras[0].startswith("# "):
        raise ValueError("README.md must start with a title (# Name)")
    body = [p for p in paras[1:] if not p.startswith("#")]
    if not body:
        raise ValueError("README.md needs a short description under its title")
    d = " ".join(body[0].split())
    if len(d) > 300:
        raise ValueError(f"the description (README.md's first paragraph) is {len(d)} characters: at most 300")
    return d


def sha256(b):
    return hashlib.sha256(b).hexdigest()


# ------------------------------------------------------------------------------------------------ building
class Builder:
    def __init__(self, fw, work):
        self.osfx = os.path.join(fw, "tools", "osfx.py")
        self.fwdir = os.path.join(fw, "firmware")
        self.work = work
        spec = importlib.util.spec_from_file_location("test_signal", os.path.join(ROOT, "tools", "test_signal.py"))
        ts = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(ts)
        import soundfile as sf
        self.wav = os.path.join(work, "test.wav")
        sf.write(self.wav, ts.make(), ts.SR, subtype="FLOAT")

    def run(self, *args):
        r = subprocess.run([sys.executable, "-I", self.osfx, *args], cwd=self.fwdir, capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr

    def build(self, src):
        out = os.path.join(self.work, "module.osfx")
        code, log = self.run("build", src, "-o", out)
        if code:
            raise ValueError("osfx.py build failed:\n" + log.strip())
        m = re.search(r"a stereo block ([\d,]+)", log)
        stereo_cost = int(m.group(1).replace(",", "")) if m else None
        return open(out, "rb").read(), stereo_cost, log

    def sound_check(self, src, ring_out):
        """the test recording through the effect at its default settings (as a mono block, and stereo if it is)"""
        import numpy as np
        import soundfile as sf
        out = os.path.join(self.work, "out.wav")
        args = ["run", src, self.wav, out] + (["--tail", "2"] if ring_out else [])
        code, log = self.run(*args)
        if code:
            raise ValueError("playing the test recording failed:\n" + log.strip())
        y, _ = sf.read(out, dtype="float32", always_2d=True)
        if not np.all(np.isfinite(y)):
            raise ValueError("its output has NaN or infinity in it")
        peak = 20 * np.log10(float(np.max(np.abs(y))) + 1e-12)
        rms = 20 * np.log10(float(np.sqrt(np.mean(y.astype(np.float64) ** 2))) + 1e-12)
        if peak > MAX_PEAK_DB:
            raise ValueError(f"at its default settings it peaks at {peak:+.1f} dBFS on the test recording (which peaks "
                             f"at -6 dBFS): at most {MAX_PEAK_DB:+.0f}")
        if rms < MIN_RMS_DB:
            raise ValueError(f"at its default settings it is nearly silent on the test recording ({rms:.0f} dBFS RMS)")
        return peak, rms


def build_effect(b, d, ident_dir):
    src = os.path.join(d, "effect.h")
    if not os.path.isfile(src):
        raise ValueError("no effect.h")
    readme = os.path.join(d, "README.md")
    if not os.path.isfile(readme):
        raise ValueError("no README.md")
    desc = description(readme)
    data, stereo_cost, log = b.build(src)
    m = read_module(data)
    if m["id"] != ident_dir:
        raise ValueError(f"its id is '{m['id']}' but its folder is effects/{ident_dir}: they must be the same")
    if not ID_RE.match(m["id"]) or len(m["id"]) > 24:
        raise ValueError(f"id '{m['id']}': [a-z0-9] then [a-z0-9._-], at most 24 bytes")
    if m["id"].startswith(RESERVED):
        raise ValueError(f"ids starting with {' or '.join(RESERVED)} are the firmware's own")
    if not m["author"]:
        raise ValueError('it has no author: .author("Your Name") in its Info')
    kind = KINDS[m["kind"]] if m["kind"] < len(KINDS) else "other"
    if kind == "other":
        raise ValueError("its kind is Other: no block of the pedal takes it")
    if (m["format"], m["abi"]) not in FIRST_FIRMWARE:
        raise ValueError(f"module format {m['format']}, ABI {m['abi']}: this script doesn't know which firmware loads it "
                         "(FIRST_FIRMWARE)")
    stereo = bool(m["flags"] & 2)
    ring_out = bool(m["flags"] & 1)
    if not m["cost"]:
        raise ValueError("its cost wasn't measured")
    for what, c in (("a block", m["cost"]), ("a stereo block", stereo_cost)):
        if c is not None and c > MAX_COST:
            raise ValueError(f"it costs {c:,} instructions per 32-sample block ({what}): the library takes at most "
                             f"{MAX_COST:,}")
    if stereo and stereo_cost is None:
        raise ValueError("osfx.py build didn't report its cost as a stereo block")
    if len(data) > MAX_SIZE:
        raise ValueError(f"the module is {len(data):,} bytes: a place in the pedal's store holds {MAX_SIZE:,}")
    peak, rms = b.sound_check(src, ring_out)
    first = FIRST_FIRMWARE[(m["format"], m["abi"])]
    entry = {
        "id": m["id"],
        "name": m["name"],
        "kind": kind,
        "version": m["version"],
        "author": m["author"],
        "description": desc,
        "knobs": [k["name"] for k in m["knobs"]],
        "stereo": stereo,
        "size": len(data),
        "cost": m["cost"],
        "cost_stereo": stereo_cost,
        "sha256": sha256(data),
        "source_sha256": sha256(open(src, "rb").read()),
        "format": m["format"],
        "abi": m["abi"],
        "min_firmware": first[0],
        "min_build": first[1],
        "file": f"{m['id']}-{m['version']}.osfx",
    }
    return entry, data, (peak, rms)


def read_previous(where):
    try:
        if re.match(r"https?://", where):
            with urllib.request.urlopen(where, timeout=30) as r:
                text = r.read()
        else:
            text = open(where, "rb").read()
        return {e["id"]: e for e in json.loads(text)["effects"]}
    except Exception as ex:                                   # (not published yet, offline: nothing to compare)
        warn(f"--previous {where}: {ex}; versions not compared")
        return None


def version_problems(entries, previous):
    out = []
    for e in entries:
        p = (previous or {}).get(e["id"])
        if not p:
            continue
        if e["version"] < p["version"]:
            out.append(f"{e['id']}: version {e['version']} is older than the published {p['version']}")
        elif e["source_sha256"] != p.get("source_sha256") and e["version"] == p["version"]:
            out.append(f"{e['id']}: its effect.h changed since the published version {p['version']}: raise its "
                       f".version() to {p['version'] + 1}")
    return out


def commit_info():
    sha = git(ROOT, "rev-parse", "HEAD", check=False)
    when = git(ROOT, "log", "-1", "--format=%cI", check=False)
    return sha or None, when or None


def write_index(out, channel, entries, base_url, fw_ref):
    sha, when = commit_info()
    for e in entries:
        e["url"] = (base_url.rstrip("/") + "/" + e["file"]) if base_url else e["file"]
    idx = {
        "format": INDEX_FORMAT,
        "channel": channel,
        "commit": sha,
        "date": when,
        "firmware_ref": fw_ref,
        "effects": sorted(entries, key=lambda e: e["id"]),
    }
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "index.json"), "w") as f:
        json.dump(idx, f, indent=1)
        f.write("\n")


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter,
                                epilog=__doc__.split("\n", 2)[2])
    p.add_argument("--out", default=os.path.join(ROOT, "dist"))
    p.add_argument("--channel", choices=["beta", "stable"], default="beta")
    p.add_argument("--base-url", help="where the files will be served (the index's url fields); default: file names only")
    p.add_argument("--firmware", help="an open-stomp-firmware checkout (default: .firmware/ at FIRMWARE_REF)")
    p.add_argument("--previous", help="the published index (file or URL) to compare versions with")
    p.add_argument("--only", nargs="+", metavar="ID", help="build only these effects")
    p.add_argument("--empty", action="store_true", help="write an index with no effects")
    a = p.parse_args()
    out = os.path.abspath(a.out)
    if a.empty:
        write_index(out, a.channel, [], a.base_url, firmware_ref())
        print(f"{out}/index.json: no effects")
        return
    fw = firmware_checkout(a.firmware)
    in_toolchain(fw)

    root = os.path.join(ROOT, "effects")
    dirs = sorted(d for d in os.listdir(root) if os.path.isdir(os.path.join(root, d)))
    if a.only:
        missing = set(a.only) - set(dirs)
        if missing:
            die(f"no effects/{', effects/'.join(sorted(missing))}")
        dirs = [d for d in dirs if d in a.only]
    previous = read_previous(a.previous) if a.previous else None
    entries, files, failed = [], {}, []
    with tempfile.TemporaryDirectory() as work:
        b = Builder(fw, work)
        for d in dirs:
            try:
                e, data, (peak, rms) = build_effect(b, os.path.join(root, d), d)
            except ValueError as ex:
                failed.append(f"effects/{d}: {ex}")
                print(f"FAIL {d}: {ex}", file=sys.stderr)
                continue
            entries.append(e)
            files[e["file"]] = data
            cs = f", stereo {e['cost_stereo']:,}" if e["stereo"] else ""
            print(f"ok   {d}: {e['name']} ({e['kind']}{', stereo' if e['stereo'] else ''}), version {e['version']}, "
                  f"{e['size']:,} bytes, {e['cost']:,} instructions a block{cs}; test recording: peak {peak:+.1f} dBFS, "
                  f"RMS {rms:+.1f} dBFS")
    failed += version_problems(entries, previous)
    names = {}
    for e in entries:
        if e["name"].lower() in names:
            failed.append(f"effects/{e['id']}: the name {e['name']} is taken by {names[e['name'].lower()]}")
        names[e["name"].lower()] = e["id"]
    if failed:
        die(f"{len(failed)} problem{'s' if len(failed) > 1 else ''}:\n  " + "\n  ".join(failed))
    os.makedirs(out, exist_ok=True)
    for f in os.listdir(out):                                 # (a clean dist: no files from an older run)
        if f.endswith(".osfx") or f == "index.json":
            os.remove(os.path.join(out, f))
    for name, data in files.items():
        open(os.path.join(out, name), "wb").write(data)
    write_index(out, a.channel, entries, a.base_url, firmware_ref())
    print(f"{out}/index.json: {len(entries)} effect{'s' if len(entries) != 1 else ''} ({a.channel})")


if __name__ == "__main__":
    main()
