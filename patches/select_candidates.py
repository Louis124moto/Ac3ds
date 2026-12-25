import re
from pathlib import Path
from collections import defaultdict

registered = {
    int(x, 16)
    for x in re.findall(
        r'SetFunction\(0x([0-9A-Fa-f]+),',
        Path("generated/default/ac1_register.cpp").read_text()
    )
}

unknown = {
    int(line.split()[0], 16)
    for line in Path("patches/raw_candidates.txt").read_text().splitlines()
    if line.strip()
}

pattern = re.compile(
    r'ADVSCAN 0x([0-9A-Fa-f]+) '
    r'ref=0x([0-9A-Fa-f]+) '
    r'inside=(\w+) pdata=(\w+) '
    r'prev=(\w+) next=(\w+) '
    r'first=0x([0-9A-Fa-f]+) '
    r'before=0x([0-9A-Fa-f]+)'
)

selected = defaultdict(set)

for line in Path("advscan.log").open():
    m = pattern.search(line)
    if not m:
        continue

    addr, ref, inside, pdata, prev, nxt, first, before = m.groups()

    addr = int(addr, 16)
    first = int(first, 16)
    before = int(before, 16)

    if addr in registered or addr not in unknown:
        continue

    if inside != "false":
        continue

    if prev != "true" and nxt != "true":
        continue

    if before not in (0x4E800420, 0x4E800020):
        continue

    if first in (0, 0xFFFFFFFF, 0x60000000):
        continue

    selected[addr].add(ref)

out = Path("patches/selected_functions.toml")

out.write_text(
    "[functions]\n" +
    "".join(f'"0x{a:08X}" = {{}}\n' for a in sorted(selected))
)

print("Registered:", len(registered))
print("Original candidates:", len(unknown))
print("Selected:", len(selected))

print("\n=== TOP 15 ===")
for a in sorted(selected, key=lambda a: -len(selected[a]))[:15]:
    print(f"0x{a:08X}: {len(selected[a])} refs")

print("\nCrash target selected:", 0x8286ED98 in selected)
print("Saved:", out)
