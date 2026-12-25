from pathlib import Path
import struct
import xxhash
import re

ROOT = Path(__file__).resolve().parent.parent
DKSH = ROOT / "shaders/dksh"
OUT = ROOT / "shaders/nfsmw_dksh.bin"

compiler_id = (
    "uam 1.1.0 + SwitchWakerHD 2d147aa (patches 1-7); "
    "SPIRV-Cross vulkan-sdk-1.4.363.0; GLSL revision 1"
)

entries = []
keys = set()

for p in sorted(DKSH.glob("*.dksh")):
    m = re.fullmatch(
        r"(vert|frag)_([0-9A-Fa-f]{16})_"
        r"([0-9A-Fa-f]{8})_([0-9A-Fa-f]{8})",
        p.stem
    )

    if not m:
        raise ValueError(f"Invalid filename: {p.name}")

    key = tuple(int(x, 16) for x in m.groups()[1:])
    data = p.read_bytes()

    assert data[:4] == b"DKSH", p.name
    assert 0 < len(data) <= 1048576, p.name
    assert key not in keys, f"Duplicate key: {key}"

    keys.add(key)
    entries.append((key, data))

assert 0 < len(entries) <= 65536

table = bytearray()
payload = bytearray()

for (h, spec, variant), data in entries:
    table += struct.pack(
        "<QIIII",
        h, spec, variant, len(data), 0
    )

    payload += data
    payload += b"\0" * ((-len(data)) % 4)

body = table + payload

header = struct.pack(
    "<4sIQIIQ",
    b"NFDK",
    2,
    xxhash.xxh3_64_intdigest(compiler_id.encode()),
    len(entries),
    0,
    xxhash.xxh3_64_intdigest(body)
)

assert len(header) == 32

OUT.write_bytes(header + body)

print("CACHE CREATED")
print("Entries:", len(entries))
print("Size:", OUT.stat().st_size, "bytes")
print("Compiler:", compiler_id)
print("Output:", OUT)
