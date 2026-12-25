import re
from pathlib import Path
from collections import Counter, defaultdict

known = set()
internal = set()

for p in Path("generated/default").glob("*.cpp"):
    s = p.read_text()

    known.update(
        int(x, 16) for x in
        re.findall(r'DEFINE_REX_FUNC\(sub_([0-9A-Fa-f]+)\)', s)
    )

    internal.update(
        int(x, 16) for x in
        re.findall(r'loc_([0-9A-Fa-f]+):', s)
    )

refs = defaultdict(list)
sections = Counter()
section = ""

for line in Path("rawscan.log").open():
    m = re.search(r'RAWSCAN SECTION (\S+)', line)
    if m:
        section = m[1]

    m = re.search(
        r'RAWSCAN PTR 0x([0-9A-Fa-f]+) -> 0x([0-9A-Fa-f]+)',
        line
    )

    if not m:
        continue

    src, dst = (int(x, 16) for x in m.groups())

    if section not in (".rdata", ".data"):
        continue

    refs[dst].append(src)

unknown = set(refs) - known - internal

print("Known functions:", len(known))
print("Unique pointer targets:", len(refs))
print("Unknown candidates:", len(unknown))

print("\n=== REFERENCE DISTRIBUTION ===")
for n, count in sorted(
    Counter(len(refs[a]) for a in unknown).items()
):
    print(f"{n} references: {count} candidates")

print("\n=== TOP 20 CANDIDATES ===")
for addr in sorted(
    unknown, key=lambda a: len(refs[a]), reverse=True
)[:20]:
    print(f"0x{addr:08X}: {len(refs[addr])} refs")

with open("patches/raw_candidates.txt", "w") as f:
    for addr in sorted(unknown):
        f.write(f"0x{addr:08X} {len(refs[addr])}\n")

print("\n=== CRASH TARGET ===")
addr = 0x8286ED98
print("Known:", addr in known)
print("Internal:", addr in internal)
print("Candidate:", addr in unknown)
print("References:", len(refs[addr]))
