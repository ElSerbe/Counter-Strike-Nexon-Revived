"""Map the 32-bit game DLLs for Store Assets' model metadata lookups."""
import struct
from pathlib import Path


def read_pe32(path):
    """Return (image base, RVA-indexed image, .text bytes) without loading the DLL."""
    data = Path(path).read_bytes()

    def invalid():
        return ValueError(f"Invalid or unsupported PE32 game DLL: {path}")

    if len(data) < 0x40 or data[:2] != b"MZ":
        raise invalid()
    pe, = struct.unpack_from("<I", data, 0x3C)
    optional = pe + 24
    if optional > len(data) or data[pe:pe + 4] != b"PE\0\0":
        raise invalid()
    count, = struct.unpack_from("<H", data, pe + 6)
    optional_size, = struct.unpack_from("<H", data, pe + 20)
    first = optional + optional_size
    if count == 0 or optional_size < 64 or first + count * 40 > len(data):
        raise invalid()
    if struct.unpack_from("<H", data, optional)[0] != 0x10B:
        raise invalid()
    base, = struct.unpack_from("<I", data, optional + 28)
    image_size, headers_size = struct.unpack_from("<II", data, optional + 56)
    # The game DLLs are much smaller; don't allocate unbounded memory from a corrupt header.
    if not (first + count * 40 <= headers_size <= min(image_size, len(data)) and image_size <= 256 * 1024**2):
        raise invalid()
    image = bytearray(image_size)
    image[:headers_size] = data[:headers_size]
    text = None
    for offset in range(first, first + count * 40, 40):
        name, virtual_size, rva, raw_size, raw_offset = struct.unpack_from("<8s4I", data, offset)
        if rva < headers_size or rva + max(virtual_size, raw_size) > image_size:
            raise invalid()
        if raw_size:
            if raw_offset < headers_size or raw_offset + raw_size > len(data):
                raise invalid()
            image[rva:rva + raw_size] = data[raw_offset:raw_offset + raw_size]
        if name.rstrip(b"\0") == b".text":
            text = (rva, rva + virtual_size)
    if text is None:
        raise invalid()
    return base, image, image[text[0]:text[1]]
