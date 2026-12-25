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
    r'inside=false pdata=false '
    r'prev=true next=true '
    r'first=0x([0-9A-Fa-f]+) '
    r'before=0x([0-9A-Fa-f]+)'
)

selected = defaultdict(set)

for line in Path("advscan.log").open():
    m = pattern.search(line)
    if not m:
        continue

    addr, ref, first, before = [
        int(x, 16) for x in m.groups()
    ]

    if addr in registered or addr not in unknown:
        continue

    if first in (0, 0xFFFFFFFF, 0x60000000):
        continue

    # Unconditional branch without link
    if (before & 0xFC000001) != 0x48000000:
        continue

    # Decode signed PPC branch displacement
    disp = before & 0x03FFFFFC
    if disp & 0x02000000:
        disp -= 0x04000000

    target = (
        disp if before & 2 else addr - 4 + disp
    ) & 0xFFFFFFFF

    # Branch must lead to a registered function
    if target not in registered:
        continue

    selected[addr].add(ref)

out = Path("patches/tail_candidates.toml")

out.write_text(
    "[functions]\n" +
    "".join(f'"0x{a:08X}" = {{}}\n'
            for a in sorted(selected))
)

print("Registered:", len(registered))
print("Unknown:", len(unknown))
print("Selected:", len(selected))

print("\n=== TOP 20 ===")
for a in sorted(selected, key=lambda a: -len(selected[a]))[:20]:
    print(f"0x{a:08X}: {len(selected[a])} refs")

print("\nCrash target selected:", 0x828B3DB8 in selected)
print("Saved:", out)
