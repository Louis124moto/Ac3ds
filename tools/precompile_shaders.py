from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import subprocess
import time

ROOT = Path(__file__).resolve().parent.parent
UAM = ROOT / "out/build/uam-host/uam"
GLSL = ROOT / "shaders/glsl"
DKSH = ROOT / "shaders/dksh"
ERRORS = ROOT / "shaders/errors"

DKSH.mkdir(parents=True, exist_ok=True)
ERRORS.mkdir(parents=True, exist_ok=True)

files = sorted(GLSL.glob("*.glsl"))

def compile_shader(src):
    stage = src.name.split("_")[0]
    dst = DKSH / (src.stem + ".dksh")

    if dst.exists() and dst.stat().st_size > 0:
        return "cached", src.name

    tmp = dst.with_suffix(".tmp")
    tmp.unlink(missing_ok=True)

    r = subprocess.run(
        [str(UAM), "-s", stage,
         "-o", str(tmp), str(src)],
        capture_output=True
    )

    if r.returncode == 0 and tmp.exists() and tmp.stat().st_size > 0:
        tmp.replace(dst)
        return "ok", src.name

    tmp.unlink(missing_ok=True)
    (ERRORS / (src.stem + ".log")).write_bytes(
        r.stdout + r.stderr
    )
    return "failed", src.name

start = time.monotonic()
stats = {"ok": 0, "failed": 0, "cached": 0}

with ThreadPoolExecutor(max_workers=6) as pool:
    for i, (status, name) in enumerate(
        pool.map(compile_shader, files), 1
    ):
        stats[status] += 1
        print(f"[{i}/{len(files)}] {status}: {name}",
              flush=True)

print("\nRESULT:", stats)
print(f"TIME: {time.monotonic()-start:.1f}s")
