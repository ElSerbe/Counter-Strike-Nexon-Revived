"""Lost content (Attack on Titan's files, from https://archive.org/details/lost-cso-content): writes the parts of
Data/lostcso.nar that hold no game file, so the launcher can build the archive on each PC from the zip it downloads.

Nexon's file system reads nothing loose, only .nar archives (a file in <game>/cstrike/ isn't found). botassist mounts
<game>/Data/lostcso.nar as the virtual folder /lostcso/ (AddNar +0xe0, then AddSearchPath "GAME", after the game's own
folders, so the game's files win). NAR v1 (nar_index.py): "NAR\\0", version 0x01000000, the files' data, the directory
(XOR + bzip2), u32 directory size ^ 0x4076551F, "NAR\\0". An entry: u16 name length, name, u32 type (0 = stored),
offset, packed size, size, timestamp, CRC-32 of the data. Directory header: 01000000 00000000 2a100000 01000000 count.

The zip never changes (MD5 below), so the directory is the same everywhere: this script writes it once into
mod/tools/data/lostcso/ - lostcso.json (the zip's MD5, the files in archive order) and lostcso_dir.bin (the directory
as it goes into the archive: compressed and encrypted, with its trailer). The launcher writes "NAR\\0" + version, each
file of the list from the zip in that order, then lostcso_dir.bin. Names, sizes and checksums only: no game file.

Fixed tables (FIXES below): files of the zip that today's game reads differently are rewritten by this script into
mod/tools/data/lostcso/override/ (the launcher takes them from there instead of the zip: "mod": true in lostcso.json).
  - maps/zbs_at_attack.cso (the rounds): "roundTime,0". Today's rules make that a one-minute round (mp_roundtime from
    it, 0x1136b2a0): two tests (2026-11-29) ended 114 s after spawning, before the first titans (80-90 s), and with the
    only round the match. Now AT_ATTACK_ROUND_TIME seconds; the Armored Titan's death (clearpoint 100) ends it sooner.
  - maps/zbs_wave_at_attack.cso (the waves): the zombies' rows end at second 80 and the first titans' row starts at 90.
    If no wave row runs and no monster is alive the round may end, so the rows now meet with no gap (zombies to 85,
    titans 80-220, 215-450, 445 onwards) and the last titans' row never ends (end time 0, as Nightmare's rows).

resource/item.csv stays out (the game's own, with the two extra rows the server needs, is the server's business).
Usage: python mod/tools/gen_lost_content.py <Lost_CSO_Content.zip> [--nar <out.nar>]   (--nar also builds the archive
the launcher would, to test it with nartool: NAR_EXTRA="<out.nar>|lostcso")
"""
import bz2
import hashlib
import json
import os
import struct
import sys
import zipfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import csodec  # noqa: E402
import nar_index  # noqa: E402

OUT = os.path.join(HERE, "data", "lostcso")
ZIP_MD5 = "3e834af40e34ae65e7eb7e087e0dd277"
LEAVE_OUT = {"resource/item.csv"}
PREFIX = "/lostcso/"
STAMP = 0x6ADDAB54  # the timestamp the original archive gives its files


def fix_wave_at_attack(body):
    """the waves' rows with no time gap between them (see FIXES)"""
    text = csodec.decrypt(body).rstrip(b"\0").decode("latin1")
    rows = [r.split(",") for r in text.replace("\r\n", "\n").split("\n")]
    changed = 0
    for r in rows[1:]:
        if len(r) < 7 or r[1] == "9999":
            continue
        zombie, start, end = r[5], r[2], r[3]
        new = None
        if zombie in ("1", "3", "112") and end == "80":
            new = (start, "85")
        elif zombie == "500" and (start, end) == ("90", "205"):
            new = ("80", "220")
        elif zombie == "501" and (start, end) == ("220", "440"):
            new = ("215", "450")
        elif zombie == "502" and (start, end) == ("450", "999999"):
            new = ("445", "0")
        if new:
            r[2], r[3] = new
            changed += 1
    if changed != 27:
        sys.exit("zbs_wave_at_attack: %d rows changed, expected 27 (not the expected table)" % changed)
    return csodec.encrypt("\r\n".join(",".join(r) for r in rows).encode("latin1"))


AT_ATTACK_ROUND_TIME = 1200  # seconds


def fix_rounds_at_attack(body):
    """a round time instead of 0 (see FIXES)"""
    text = csodec.decrypt(body).rstrip(b"\0").decode("latin1")
    lines = text.split("\r\n")
    for i, line in enumerate(lines):
        cells = line.split(",")
        if cells[0] == "roundTime":
            if cells[1] != "0":
                sys.exit("zbs_at_attack: roundTime is %s, expected 0 (not the expected table)" % cells[1])
            cells[1] = str(AT_ATTACK_ROUND_TIME)
            lines[i] = ",".join(cells)
            return csodec.encrypt("\r\n".join(lines).encode("latin1"))
    sys.exit("zbs_at_attack: no roundTime row")


FIXES = {"maps/zbs_at_attack.cso": fix_rounds_at_attack, "maps/zbs_wave_at_attack.cso": fix_wave_at_attack}


def build(zip_path):
    data = open(zip_path, "rb").read()
    md5 = hashlib.md5(data).hexdigest()
    if md5 != ZIP_MD5:
        sys.exit("not the expected zip (MD5 %s, expected %s)" % (md5, ZIP_MD5))
    z = zipfile.ZipFile(zip_path)
    files, bodies, entries = [], [], b""
    off = 8
    for info in sorted(z.infolist(), key=lambda i: i.filename.lower()):
        name = info.filename
        if info.is_dir() or name in LEAVE_OUT:
            continue
        body = z.read(info)
        entry = {"name": name, "size": len(body), "crc": "%08x" % zlib.crc32(body)}
        if name in FIXES:
            body = FIXES[name](body)
            fixed = os.path.join(OUT, "override", *name.split("/"))
            os.makedirs(os.path.dirname(fixed), exist_ok=True)
            with open(fixed, "wb") as f:
                f.write(body)
            entry = {"name": name, "size": len(body), "crc": "%08x" % zlib.crc32(body), "mod": True}
        files.append(entry)
        bodies.append(body)
        nb = (PREFIX + name).encode("latin1")
        entries += struct.pack("<H", len(nb)) + nb + struct.pack("<6I", 0, off, len(body), len(body), STAMP,
                                                                  zlib.crc32(body))
        off += len(body)
    plain = bytes.fromhex("01000000000000002a10000001000000") + struct.pack("<I", len(files)) + entries
    blob = nar_index._dexor(bz2.compress(plain, 9))  # XOR is its own inverse
    tail = blob + struct.pack("<I", len(blob) ^ 0x4076551F) + b"NAR\0"
    return md5, files, bodies, tail


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    md5, files, bodies, tail = build(sys.argv[1])
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, "lostcso.json"), "w", newline="\n") as f:
        json.dump({"zip": "Lost_CSO_Content.zip", "url": "https://archive.org/download/lost-cso-content/Lost_CSO_Content.zip",
                   "md5": md5, "nar": "lostcso.nar", "folder": "lostcso", "files": files}, f, indent=1)
        f.write("\n")
    with open(os.path.join(OUT, "lostcso_dir.bin"), "wb") as f:
        f.write(tail)
    print("%d files, directory %d bytes" % (len(files), len(tail)))
    if "--nar" in sys.argv:
        out = sys.argv[sys.argv.index("--nar") + 1]
        with open(out, "wb") as f:
            f.write(b"NAR\0" + struct.pack("<I", 0x01000000))
            for b in bodies:
                f.write(b)
            f.write(tail)
        print("wrote", out, [e[0] for e in nar_index.read_dir(out)][:3])


if __name__ == "__main__":
    main()
