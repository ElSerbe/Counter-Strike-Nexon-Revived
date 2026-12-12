#!/usr/bin/env python3
"""Patch (or unpatch) Counter-Strike Nexon for Counter-Strike Nexon: Revived on Linux / Steam Deck, without the launcher.

It does what the launcher's Patcher does (launcher/Core.cs, Patcher.Check/Apply/Restore) from mod/patches.json, whose
file offsets are worked out when the release is built (build_release.py): no pefile, no .NET, only the Python 3 that
SteamOS ships with (#18, #73).

  python3 csnz-patch.py status <game>/Bin
  python3 csnz-patch.py apply  <game>/Bin
  python3 csnz-patch.py revert <game>/Bin

Each patch place is original (the game's bytes), patched (this release's bytes first, the original ones after them),
outdated (an older release's bytes, rewritten by apply) or different (neither: Steam updated the game, so nothing is
written). Files whose places are all original are copied to mod/backup/original/Bin before the first write, as the
launcher does, so revert undoes the launcher's patches too. What else the launcher's Play does is the launcher's to undo
(its Restore, or Steam's "Verify integrity of game files"): the lost maps' archive (Data/lostcso.nar, not made here; the
game plays without it) and, under Proton, the Goldberg emulator's steam_api.dll in place of Valve's.
"""
import argparse
import json
import shutil
import sys
from pathlib import Path

ORIGINAL, PATCHED, OUTDATED, DIFFERENT = "original", "patched", "outdated", "different"


def find_mod(start: Path) -> Path:
    # the script sits in mod/tools/linux (or anywhere with --mod)
    for p in [start, *start.parents]:
        if (p / "patches.json").is_file():
            return p
    sys.exit("mod/patches.json not found (it comes with the release zip, not with the repository): pass --mod <the mod folder>")


def check(f, p) -> str:
    orig, new = bytes.fromhex(p["orig"]), bytes.fromhex(p["new"])
    f.seek(p["offset"])
    cur = f.read(len(orig))
    if len(cur) != len(orig):
        return DIFFERENT
    if cur == orig:
        return ORIGINAL
    if cur[:len(new)] == new and cur[len(new):] == orig[len(new):]:
        return PATCHED
    for old in map(bytes.fromhex, p.get("prev") or []):
        if cur[:len(old)] == old and cur[len(old):] == orig[len(old):]:
            return OUTDATED
    return DIFFERENT


def survey(bin_dir: Path, patches) -> dict:
    states = {}
    for p in patches:
        path = bin_dir / p["file"]
        if not path.is_file():
            states.setdefault(p["file"], []).append(DIFFERENT)
            continue
        with open(path, "rb") as f:
            states.setdefault(p["file"], []).append(check(f, p))
    return states


def status(bin_dir: Path, mod: Path, lst) -> int:
    states = survey(bin_dir, lst["patches"])
    total = {s: 0 for s in (ORIGINAL, PATCHED, OUTDATED, DIFFERENT)}
    for name, ss in sorted(states.items()):
        counts = {s: ss.count(s) for s in total if ss.count(s)}
        for s, n in counts.items():
            total[s] += n
        print(f"  {name:24} " + ", ".join(f"{n} {s}" for s, n in counts.items()))
    ours = [x for x in lst["files"] if x.get("overwrite")]
    missing = [x["dst"] for x in ours if not (bin_dir / x["dst"]).is_file()]
    print(f"mod {lst['version']}: {total[PATCHED]} patched, {total[ORIGINAL]} original, {total[OUTDATED]} outdated, "
          f"{total[DIFFERENT]} different; mod files missing from Bin: {len(missing)} of {len(ours)}")
    if total[DIFFERENT]:
        print("Some places match neither the game nor the mod: Steam updated the game, or the files were changed.")
        return 2
    return 0


def apply(bin_dir: Path, mod: Path, lst) -> int:
    states = survey(bin_dir, lst["patches"])
    bad = sorted(f for f, ss in states.items() if DIFFERENT in ss)
    if bad:
        print("These game files don't match the mod: " + ", ".join(bad) +
              ".\nSteam probably updated the game: nothing was written. Check for an update of the mod.", file=sys.stderr)
        return 2
    backup = mod / "backup" / "original" / "Bin"
    backup.mkdir(parents=True, exist_ok=True)
    for name, ss in states.items():
        if all(s == ORIGINAL for s in ss):
            src, dst = bin_dir / name, backup / name
            st = src.stat()
            if not (dst.is_file() and dst.stat().st_size == st.st_size and int(dst.stat().st_mtime) == int(st.st_mtime)):
                shutil.copy2(src, dst)
                print(f"  backed up {name}")
    done = 0
    by_file = {}
    for p in lst["patches"]:
        by_file.setdefault(p["file"], []).append(p)
    for name, ps in by_file.items():
        with open(bin_dir / name, "r+b") as f:
            for p in ps:
                if check(f, p) in (ORIGINAL, OUTDATED):
                    f.seek(p["offset"])
                    f.write(bytes.fromhex(p["new"]))
                    done += 1
    kept_dir = mod / "backup" / "settings"
    copied = 0
    for x in lst["files"]:
        src, dst, kept = mod / x["src"], bin_dir / x["dst"], kept_dir / x["dst"]
        overwrite = x.get("overwrite")
        if not overwrite and not dst.exists() and kept.is_file():
            src = kept  # the player's settings from before an unpatch
        if not src.is_file() or (dst.exists() and not overwrite):
            continue
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        copied += 1
    print(f"Game patched: {done} new patch places, {len(lst['patches']) - done} already in place, "
          f"{copied} mod files copied into Bin.")
    return 0


def revert(bin_dir: Path, mod: Path, lst) -> int:
    states = survey(bin_dir, lst["patches"])
    backup, kept_dir = mod / "backup" / "original" / "Bin", mod / "backup" / "settings"
    complete = True
    for name, ss in states.items():
        if all(s == ORIGINAL for s in ss):
            continue
        if PATCHED not in ss and OUTDATED not in ss:
            print(f"  {name} isn't patched by this mod (Steam updated it?): left as it is")
            continue
        if (backup / name).is_file():
            shutil.copy2(backup / name, bin_dir / name)
            print(f"  restored {name}")
        else:
            print(f"  no backup of {name}: Steam's \"Verify integrity of game files\" puts it back")
            complete = False
    for x in lst["files"]:
        dst = bin_dir / x["dst"]
        if not dst.is_file():
            continue
        if not x.get("overwrite"):
            # the player's settings (botassist.ini...): kept aside for the next apply
            keep = kept_dir / x["dst"]
            keep.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(dst, keep)
        dst.unlink()
    shutil.rmtree(bin_dir / "botassist_tables", ignore_errors=True)
    print("The game is back to Steam's files." if complete else
          "The mod's files are out of Bin; Steam has to put back the files without a backup.")
    return 0 if complete else 1


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("action", choices=["status", "apply", "revert"])
    ap.add_argument("bin", type=Path, help="the game's Bin folder (the one with cstrike-online.exe)")
    ap.add_argument("--mod", type=Path, help="the mod folder with patches.json (default: found above this script)")
    a = ap.parse_args()
    if not (a.bin / "cstrike-online.exe").is_file():
        sys.exit(f"{a.bin} has no cstrike-online.exe: pass the game's Bin folder")
    mod = a.mod or find_mod(Path(__file__).resolve().parent)
    lst = json.loads((mod / "patches.json").read_text(encoding="utf-8"))
    return {"status": status, "apply": apply, "revert": revert}[a.action](a.bin, mod, lst)


if __name__ == "__main__":
    sys.exit(main())
