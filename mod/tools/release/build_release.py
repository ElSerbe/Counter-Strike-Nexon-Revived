"""Builds a release of CSNZ Revived into dist/ (at the repository's root):

  dist/CSNZ-Revived-<version>.zip          the mod: every file Git tracks under mod/ at HEAD, the built binaries
                                           (botassist.asi, CSNZ_Server.exe and its DLLs, nartool.exe) and
                                           mod/patches.json (the client patches with their file offsets)
  dist/CSNZ-Offline-Revived-<version>-for-old-launchers.zip  the same zip under the project's old name, for
                                           launchers up to v1.1.30
  dist/CSNZ-Revived-Launcher.exe           the launcher (launcher/, .NET Framework 4.8)

No file of the game goes in: the launcher patches the player's own Steam copy. Nor does anything of the player's:
accounts (UserDatabase.db3), the server's certificate and key (the launcher makes them on each PC), logs, backups,
or the pictures exported from the game (the launcher's Pictures button makes them from the player's game).

Usage: python mod/tools/release/build_release.py      (version: mod/VERSION; needs git, pefile and the .NET SDK)
       Then it installs the release into Play/ (the user's own copy) for a local test before publishing, like the
       launcher's Update: accounts, settings and state stay. --no-play skips that; --play-only only does that.

Signing: with CSNZ_SIGN_CERT set to the SHA-1 thumbprint of a code signing certificate in the Windows certificate
store (a Certum open source certificate through SimplySign, for example), our own programs are signed with signtool
before they're packed: the launcher, botassist.asi, CSNZ_Server.exe, nartool.exe and the Steam bridge. The MinGW
DLLs aren't ours and stay as they come. CSNZ_SIGN_TIMESTAMP changes the timestamp server (Certum's by default).
Antivirus programs and Windows SmartScreen trust signed programs far more than unsigned ones.
"""
import io
import json
import os
import shutil
import subprocess
import sys
import tarfile
import hashlib
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
MOD = ROOT / "mod"
DIST = ROOT / "dist"
sys.path.insert(0, str(MOD / "tools"))
import apply_patches  # noqa: E402

# built files Git doesn't keep (paths under mod/)
BINARIES = [
    "tools/botassist/botassist.asi",
    "server/CSNZ_Server/bin/CSNZ_Server.exe",
    "server/CSNZ_Server/bin/libgcc_s_seh-1.dll",
    "server/CSNZ_Server/bin/libstdc++-6.dll",
    "server/CSNZ_Server/bin/libwinpthread-1.dll",
    "tools/nartool/nartool.exe",
    "tools/steambridge/out/CSNZ-SteamBridge.exe",  # built below (online play through Steam)
    "tools/steambridge/out/CSNZ-SteamBridge.exe.config",
    "amxx/amxx.zip",  # server plugins (mod/amxx/build.py)
]
# our own programs, signed when CSNZ_SIGN_CERT is set
SIGNED = [
    "tools/botassist/botassist.asi",
    "server/CSNZ_Server/bin/CSNZ_Server.exe",
    "tools/nartool/nartool.exe",
    "tools/steambridge/out/CSNZ-SteamBridge.exe",
]
# tracked but not for players
LEAVE_OUT = ["mod/CSNZ_Offline.ps1"]  # the developer's old launcher (his paths)
# the project's name until v1.1.30 ("Counter-Strike Nexon: Offline Revived")
LEGACY_PREFIX = "CSNZ-Offline-Revived-"


def patch_list(version: str) -> dict:
    """apply_patches.PATCHES with file offsets, read from the untouched copies (or the game, whose layout is the same)."""
    out = {"version": version, "patches": [], "files": []}
    for name, va, orig, new, note in apply_patches.PATCHES:
        src = MOD / "backup" / "original" / "Bin" / name
        if not src.exists():
            sys.exit(f"missing {src}: the offsets come from the original files")
        out["patches"].append({"file": name, "va": hex(va), "offset": apply_patches.file_offset(src, va),
                               "orig": orig.hex(), "new": new.hex(), "note": note,
                               "prev": [b.hex() for b in apply_patches.PREVIOUS.get((name, va), [])]})
    for src, name, overwrite in apply_patches.EXTRA_FILES:
        out["files"].append({"src": src.relative_to(MOD).as_posix(), "dst": name, "overwrite": overwrite})
    return out


def signtool():
    kits = sorted(Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"), "Windows Kits", "10", "bin").glob("10.*/x64/signtool.exe"))
    if not kits:
        sys.exit("CSNZ_SIGN_CERT is set but signtool.exe wasn't found (Windows SDK)")
    return str(kits[-1])


def sign(files):
    """Signs the files with the certificate named by CSNZ_SIGN_CERT (nothing happens without it)."""
    cert = os.environ.get("CSNZ_SIGN_CERT", "").replace(" ", "")
    if not cert:
        print("not signed (CSNZ_SIGN_CERT isn't set)")
        return
    stamp = os.environ.get("CSNZ_SIGN_TIMESTAMP", "http://time.certum.pl")
    subprocess.run([signtool(), "sign", "/sha1", cert, "/fd", "sha256", "/tr", stamp, "/td", "sha256",
                    "/d", "Counter-Strike Nexon: Revived", "/du", "https://github.com/ElSerbe/Counter-Strike-Nexon-Revived",
                    *[str(f) for f in files]], check=True)
    subprocess.run([signtool(), "verify", "/pa", *[str(f) for f in files]], check=True, stdout=subprocess.DEVNULL)
    print(f"signed {len(files)} files")


def data_reads():
    """Every table that goes in the package can be read as the launcher and the server read it: one comment in the wrong place
    in 2.4.1 stopped the extraction of the game's pictures on the players' PCs."""
    sys.path.insert(0, str(ROOT / "mod/tools"))
    from export_shop_assets import read_json
    files = subprocess.run(["git", "ls-files", "mod/server/CSNZ_Server/bin/Data/*.json", "mod/tools/botassist/mods/*.json", "launcher/lang/*.json"],
                           cwd=ROOT, capture_output=True, text=True, check=True).stdout.splitlines()
    bad = []
    for name in files:
        if "/scenariotx_" in name: # (Nexon's own, which only the game reads)
            continue
        try:
            read_json((ROOT / name).read_text(encoding="utf-8-sig"))
        except ValueError as e:
            bad.append(f"{name}: {e}")
    if bad:
        sys.exit("These tables can't be read:\n  " + "\n  ".join(bad))
    print(f"{len(files)} tables read")


def up_to_date():
    """the lists made from everything else: made again, and committed if they changed (the zip takes them from HEAD)"""
    texts = ROOT / "otro" / "gaz-gold" / "repo" / "Resource" / "cso_na_en.txt" # (the game's own, Nexon's: only where a release is made)
    jobs = [(["gen_translation_texts.py"], "mod/translation/texts.txt")]
    if texts.exists():
        jobs.append((["gen_item_wiki.py", str(texts)], "docs/wiki"))
    for script, made in jobs:
        subprocess.run([sys.executable, "-X", "utf8", str(MOD / "tools" / script[0]), *script[1:]], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        git = lambda *a: subprocess.run(["git", "-C", str(ROOT), *a, "--", made], check=True, capture_output=True, text=True).stdout.strip()
        if git("diff", "--numstat", "HEAD") or git("ls-files", "--others", "--exclude-standard"):
            sys.exit(f"{made} was behind: it has just been made again. Commit it, and run this once more.")


def main():
    data_reads()
    up_to_date()
    version = (MOD / "VERSION").read_text().strip()
    DIST.mkdir(exist_ok=True)
    # the Steam bridge (x86, .NET Framework 4.8)
    subprocess.run(["dotnet", "build", str(MOD / "tools" / "steambridge" / "SteamBridge.csproj"), "-c", "Release",
                    "-o", str(MOD / "tools" / "steambridge" / "out"), f"-p:Version={version}", "-nologo", "-v", "q"], check=True)
    for b in BINARIES:
        if not (MOD / b).exists():
            sys.exit(f"missing build output mod/{b}")
    sign([MOD / b for b in SIGNED])

    # the mod at HEAD, as Git has it
    tar = subprocess.run(["git", "-C", str(ROOT), "archive", "--format=tar", "HEAD", "mod"], check=True, capture_output=True).stdout
    zpath = DIST / f"CSNZ-Revived-{version}.zip"
    count = 0
    hashes = {} # the launcher's More > Verify the mod's files (#161): mod/files.json
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z, tarfile.open(fileobj=io.BytesIO(tar)) as t:
        for m in t.getmembers():
            if not m.isfile() or m.name in LEAVE_OUT or m.name == "mod/VERSION":
                continue
            data = t.extractfile(m).read()
            z.writestr(m.name, data)
            if verified(m.name):
                hashes[m.name] = hashlib.sha256(data).hexdigest()
            count += 1
        for b in BINARIES:
            z.write(MOD / b, "mod/" + b)
            hashes["mod/" + b] = hashlib.sha256((MOD / b).read_bytes()).hexdigest()
            count += 1
        z.writestr("mod/patches.json", json.dumps(patch_list(version), indent=1))
        z.writestr("mod/VERSION", version + "\n")
        z.writestr("mod/files.json", json.dumps({"version": version, "files": dict(sorted(hashes.items()))}, indent=0))
    print(f"{zpath.name}: {count + 3} files ({len(hashes)} in files.json), {zpath.stat().st_size / 1048576:.1f} MB")
    # (until v1.1.40 the same zip went out a second time as CSNZ-Offline-Revived-<v>-for-old-launchers.zip, for launchers
    # up to v1.1.30; the user's decision (2026-11-22): one zip, those players download the new launcher by hand)
    for old in DIST.glob(f"{LEGACY_PREFIX}*.zip"):
        old.unlink()

    # the launcher, with the same version
    out = DIST / "launcher-build"
    subprocess.run(["dotnet", "build", str(ROOT / "launcher" / "CsnzLauncher.csproj"), "-c", "Release", "-o", str(out),
                    f"-p:Version={version}", "-nologo", "-v", "q"], check=True)
    exe = DIST / "CSNZ-Revived-Launcher.exe"
    shutil.copy2(out / "CSNZ-Revived-Launcher.exe", exe)
    sign([exe])
    shutil.rmtree(out)
    print(f"{exe.name}: {exe.stat().st_size / 1024:.0f} KB")
    if "--no-play" not in sys.argv:
        install_into_play(zpath, exe)


# the player's state: kept when an update brings its own copy (the launcher's Installer.KeepIfPresent)
KEEP_IF_PRESENT = {
    "mod/server/CSNZ_Server/bin/Data/BotPresets.json",
    "mod/server/CSNZ_Server/bin/Data/BingoState.json",
    "mod/server/CSNZ_Server/bin/Data/ZSRiftState.json",
    "mod/server/CSNZ_Server/bin/Data/botnames.txt",
}


# left out of mod/files.json: what the server, the launcher or the player change on purpose. The tables next to the server
# (ServerConfig.json, Shop.json, ItemBox.json... the server and the launcher save them), the player's state in Data
# (*State.json and the rest of KEEP_IF_PRESENT) and Studio's folder (the server writes the maps there)
SERVER_BIN = "mod/server/CSNZ_Server/bin/"


def verified(name: str) -> bool:
    if name in KEEP_IF_PRESENT or name == "mod/patches.json":
        return False
    if name.startswith(SERVER_BIN):
        rest = name[len(SERVER_BIN):]
        if "/" not in rest and rest.endswith(".json"):
            return False
        if rest.startswith("Data/Studio/") or (rest.startswith("Data/") and rest.endswith("State.json")):
            return False
    return True


def install_into_play(zpath: Path, exe: Path):
    """The release goes into Play/ (the user's own install, gitignored) before it's published, exactly as the launcher's
    Update would install it: the mod's files are replaced, the player's accounts, settings and state stay."""
    play = ROOT / "Play"
    if not play.is_dir():
        print("No Play folder: the release wasn't installed for a local test.")
        return
    written = kept = 0
    try:
        with zipfile.ZipFile(zpath) as z:
            for entry in z.infolist():
                name = entry.filename.replace("\\", "/")
                if not name.startswith("mod/") or ".." in name or name.endswith("/"):
                    continue
                dest = play / name
                if dest.exists() and name in KEEP_IF_PRESENT:
                    kept += 1
                    continue
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(z.read(entry))
                written += 1
    except PermissionError as e:
        sys.exit(f"Play: {e.filename or 'a file of the mod'} is in use. Close the game and the server started from Play, "
                 f"then run build_release.py --play-only")
    # the launcher under its current name; an old-named copy (CSNZ-Offline-Revived-Launcher.exe, which a desktop shortcut
    # may still open) gets the new one too: started, it moves itself to the current name and fixes the shortcut
    target = play / exe.name
    old = play / f"{LEGACY_PREFIX}Launcher.exe"
    try:
        shutil.copy2(exe, target)
        if old.exists():
            shutil.copy2(exe, old)
        launcher = "and the launcher"
    except PermissionError:
        # the launcher is open (its own .exe can't be replaced while it runs): the mod's files are in all the same
        launcher = f"but not the launcher: {exe.name} is open (close it and run build_release.py --play-only for it)"
    print(f"Play: installed {written} files ({kept} of the player's own kept) {launcher}, for a local test.")


if __name__ == "__main__":
    if "--play-list" in sys.argv:
        # only Play's list of what the launcher copies into the game: a build copied by hand needs it when there are new files
        # (a .navtxt or a table that isn't in the list never reaches the game)
        out = ROOT / "Play" / "mod" / "patches.json"
        version = json.loads(out.read_text())["version"]
        out.write_text(json.dumps(patch_list(version), indent=1), newline="\n")
        print(f"{out}: {len(apply_patches.EXTRA_FILES)} files")
        missing = [s for s, _, _ in apply_patches.EXTRA_FILES if not (ROOT / "Play" / s.relative_to(ROOT)).exists()]
        for s in missing:
            print(f"  not in Play: {s}")
    elif "--play-only" in sys.argv:
        # the release already in dist/ into Play, without building it again
        v = (MOD / "VERSION").read_text().strip()
        install_into_play(DIST / f"CSNZ-Revived-{v}.zip", DIST / "CSNZ-Revived-Launcher.exe")
    else:
        main()
