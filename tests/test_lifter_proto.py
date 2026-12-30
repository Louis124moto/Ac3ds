#!/usr/bin/env python3
"""Differential test: compares lifted C11 code from tools/lifter_proto.py against
the x86-32 reference interpreter src/x86_core.c using the host gcc compiler."""

from __future__ import annotations

import pathlib
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

from lifter_proto import lift_block_to_c  # noqa: E402


class TestLifterDifferential(unittest.TestCase):
    def test_sum_loop_matches_interpreter(self) -> None:
        # Computes sum(1..10) = 55 in EBX, leaves EAX = 0, pushes/pops EBX, halts.
        prog = bytes([
            0xB8, 0x0A, 0x00, 0x00, 0x00,  # mov eax, 10
            0xBB, 0x00, 0x00, 0x00, 0x00,  # mov ebx, 0
            0x01, 0xC3,                    # add ebx, eax
            0x48,                          # dec eax
            0x75, 0xFB,                    # jnz -5
            0x53,                          # push ebx
            0x59,                          # pop ecx
            0xF4,                          # hlt
        ])
        base = 0x00401000
        lifted_c = lift_block_to_c(prog, base, "lifted_sum")

        harness_c = f"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "x86_core.h"

{lifted_c}

int main(void) {{
    uint8_t code[64];
    uint8_t stack_a[128];
    uint8_t stack_b[128];
    const uint8_t prog[] = {{{",".join(str(b) for b in prog)}}};
    memset(code, 0, sizeof(code));
    memset(stack_a, 0, sizeof(stack_a));
    memset(stack_b, 0, sizeof(stack_b));
    memcpy(code, prog, sizeof(prog));

    ac3ds_guest_mem_t mem_a, mem_b;
    ac3ds_guest_mem_init(&mem_a, 1024);
    ac3ds_guest_mem_init(&mem_b, 1024);
    assert(ac3ds_guest_mem_map(&mem_a, "code", 0x{base:08x}u, sizeof(code), AC3DS_MEM_READ | AC3DS_MEM_EXEC, code) == 0);
    assert(ac3ds_guest_mem_map(&mem_a, "stack", 0x00300000u, sizeof(stack_a), AC3DS_MEM_RW, stack_a) == 0);
    assert(ac3ds_guest_mem_map(&mem_b, "code", 0x{base:08x}u, sizeof(code), AC3DS_MEM_READ | AC3DS_MEM_EXEC, code) == 0);
    assert(ac3ds_guest_mem_map(&mem_b, "stack", 0x00300000u, sizeof(stack_b), AC3DS_MEM_RW, stack_b) == 0);

    ac3ds_x86_cpu_t cpu_a, cpu_b;
    ac3ds_x86_init(&cpu_a, &mem_a, 0x{base:08x}u, 0x00300080u);
    ac3ds_x86_init(&cpu_b, &mem_b, 0x{base:08x}u, 0x00300080u);

    assert(ac3ds_x86_run(&cpu_a, 200u) == AC3DS_X86_HALT);
    assert(lifted_sum(&cpu_b) == AC3DS_X86_HALT);

    assert(cpu_a.gpr[AC3DS_REG_EBX] == 55u);
    assert(cpu_a.gpr[AC3DS_REG_ECX] == 55u);
    assert(memcmp(cpu_a.gpr, cpu_b.gpr, sizeof(cpu_a.gpr)) == 0);
    assert(cpu_a.eip == cpu_b.eip);
    assert(cpu_a.eflags == cpu_b.eflags);
    assert(cpu_a.inst_count == cpu_b.inst_count);
    assert(memcmp(stack_a, stack_b, sizeof(stack_a)) == 0);
    return 0;
}}
"""
        with tempfile.TemporaryDirectory() as tmp:
            src = pathlib.Path(tmp) / "diff.c"
            exe = pathlib.Path(tmp) / "diff"
            src.write_text(harness_c, encoding="utf-8")
            subprocess.run(
                [
                    "gcc", "-Wall", "-Wextra", "-Werror", "-std=c11", "-O2",
                    f"-I{ROOT / 'src'}",
                    str(ROOT / "src" / "guest_mem.c"),
                    str(ROOT / "src" / "x86_core.c"),
                    str(src),
                    "-o", str(exe),
                ],
                check=True,
            )
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    unittest.main()
