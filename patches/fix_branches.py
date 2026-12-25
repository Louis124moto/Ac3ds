from pathlib import Path

p = Path("generated/default/ac1_recomp.65.cpp")
s = p.read_text()

for src, dst in [
    ("8259F860", "8259F86C"),
    ("8259F888", "8259F890"),
]:
    old = f'if (!ctx.cr6.eq) REX_FATAL("Unresolved branch from 0x{src} to 0x{dst}");'
    new = f'if (!ctx.cr6.eq) goto loc_{dst};'

    if old in s:
        s = s.replace(old, new)
        print(f"Patched: {src} -> {dst}")
    elif new in s:
        print(f"Already patched: {dst}")
    else:
        raise RuntimeError(f"Unexpected code: {dst}")

p.write_text(s)
