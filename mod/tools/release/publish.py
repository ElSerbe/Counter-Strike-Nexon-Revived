#!/usr/bin/env python3
"""Publishes the release that build_release.py left in dist/, or checks one that's published.

    python mod/tools/release/publish.py <notes.md>          says what it would publish
    python mod/tools/release/publish.py <notes.md> --go     publishes it, then compares what GitHub has
    python mod/tools/release/publish.py --check v2.3.0      only compares a published one with dist/

2.3.0 was put together by hand, with the launcher of launcher/bin instead of dist's: a test build that called itself 1.0.0. It
updated itself to itself and started again, over and over, for everybody who updated in those two hours (#367). So: the files
come from dist/ only, each has to say the version of mod/VERSION, and what GitHub serves is compared with them."""
import hashlib, json, pathlib, shutil, struct, subprocess, sys, zipfile

ROOT = pathlib.Path(__file__).resolve().parents[3]
DIST = ROOT / "dist"
REPO = "ElSerbe/Counter-Strike-Nexon-Revived"


def run(*args):
    r = subprocess.run(args, cwd=ROOT, capture_output=True, text=True, encoding="utf-8")
    if r.returncode:
        sys.exit(f"{' '.join(args[:3])}: {r.stderr.strip()[:600]}")
    return r.stdout.strip()


def exe_version(path):
    data = path.read_bytes()
    at = data.find(struct.pack("<I", 0xFEEF04BD))  # VS_FIXEDFILEINFO
    if at < 0:
        return "none"
    high, low = struct.unpack_from("<II", data, at + 8)
    return f"{high >> 16}.{high & 0xffff}.{low >> 16}"


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def files(version):
    """The release's files, each checked; stops at the first that isn't this version's."""
    package, launcher = DIST / f"CSNZ-Revived-{version}.zip", DIST / "CSNZ-Revived-Launcher.exe"
    for f in (package, launcher):
        if not f.exists():
            sys.exit(f"{f.name} isn't in dist/: run build_release.py first")
    with zipfile.ZipFile(package) as z:
        inside = z.read("mod/VERSION").decode().strip()
    says = exe_version(launcher)
    if inside != version or says != version:
        sys.exit(f"not {version}: the package says {inside}, the launcher {says}")
    old = DIST / f"CSNZ-Offline-Revived-{version}.zip"  # (the name that launchers up to v1.1.30 look for)
    if not old.exists() or sha(old) != sha(package):
        shutil.copyfile(package, old)
    return [package, old, launcher]


def compare(tag, wanted):
    assets = {a["name"]: a for a in json.loads(run("gh", "release", "view", tag, "--repo", REPO, "--json", "assets"))["assets"]}
    bad = 0
    for f in wanted:
        a = assets.pop(f.name, None)
        ok = a and a.get("digest") == "sha256:" + sha(f)
        bad += not ok
        print(("PASS " if ok else "FAIL ") + f.name + ("" if a else ": GitHub doesn't have it"))
    for name in assets:
        print("extra:", name)
    latest = run("gh", "api", f"repos/{REPO}/releases/latest", "-q", ".tag_name")
    print(("PASS " if latest == tag else "FAIL ") + f"GitHub's latest is {latest}")
    return bad + (latest != tag)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if "--check" in sys.argv:
        tag = args[0] if args else "v" + (ROOT / "mod" / "VERSION").read_text().strip()
        sys.exit(compare(tag, files(tag.lstrip("v"))))
    if not args or not pathlib.Path(args[0]).exists():
        sys.exit(__doc__)
    version = (ROOT / "mod" / "VERSION").read_text().strip()
    tag, notes, wanted = "v" + version, pathlib.Path(args[0]).resolve(), files(version)
    head = run("git", "rev-parse", "HEAD")
    print(f"{tag} at {head[:7]}, notes {notes.name} ({len(notes.read_text(encoding='utf-8').splitlines())} lines)")
    for f in wanted:
        print(f"  {f.name}  {f.stat().st_size}  {sha(f)[:16]}")
    if subprocess.run(["gh", "release", "view", tag, "--repo", REPO], capture_output=True).returncode == 0:
        sys.exit(f"{tag} is published already: --check {tag} compares it")
    if "--go" not in sys.argv:
        return print("nothing published: --go does it")
    if subprocess.run(["gh", "api", f"repos/{REPO}/commits/{head}"], capture_output=True).returncode:
        sys.exit("push first: GitHub doesn't have this commit")
    print(run("gh", "release", "create", tag, "--repo", REPO, "--target", head, "--title", tag, "--notes-file", str(notes), *map(str, wanted)))
    sys.exit(compare(tag, wanted))


if __name__ == "__main__":
    main()
