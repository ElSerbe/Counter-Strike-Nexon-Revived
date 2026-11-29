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
import nar_index  # noqa: E402

OUT = os.path.join(HERE, "data", "lostcso")
ZIP_MD5 = "3e834af40e34ae65e7eb7e087e0dd277"
LEAVE_OUT = {"resource/item.csv"}
PREFIX = "/lostcso/"
STAMP = 0x6ADDAB54  # the timestamp the original archive gives its files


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
        files.append({"name": name, "size": len(body), "crc": "%08x" % zlib.crc32(body)})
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
