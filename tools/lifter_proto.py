#!/usr/bin/env python3
"""Clean-room x86-32 -> C11 static lifter prototype for Ac3ds ARMv6K feasibility.

Translates the bring-up x86-32 subset (matching src/x86_core.h) into standalone
portable C11 code targeting `ac3ds_x86_cpu_t` and `ac3ds_guest_mem_t`, enabling
differential testing against the reference interpreter `ac3ds_x86_run()`.
"""

from __future__ import annotations

import struct
from typing import List


def _s8(b: int) -> int:
    return b - 256 if b >= 128 else b


def _s32(v: int) -> int:
    return v - 0x100000000 if v >= 0x80000000 else v


def lift_block_to_c(code: bytes, base_eip: int, func_name: str = "lifted_fn") -> str:
    """Lifts an x86-32 byte buffer starting at `base_eip` into a C11 function."""
    lines: List[str] = [
        '#include "x86_core.h"',
        "",
        f"ac3ds_x86_status_t {func_name}(ac3ds_x86_cpu_t *cpu) {{",
        "    if (cpu == NULL || cpu->mem == NULL) { return AC3DS_X86_FAULT_ARG; }",
        "    uint32_t tmp_a = 0, tmp_b = 0, tmp_r = 0, cf = 0;",
        "    (void)tmp_a; (void)tmp_b; (void)tmp_r; (void)cf;",
        f"    goto L_{base_eip:08x};",
        "",
    ]

    i = 0
    n = len(code)
    labels = set()
    ops = []

    while i < n:
        eip = base_eip + i
        op = code[i]
        i += 1
        body: List[str] = []

        if op == 0x90:  # NOP
            body.append("/* nop */")
        elif op in (0xF4, 0xCC):  # HLT / INT3
            body.append(f"cpu->eip = 0x{eip + 1:08x}u; cpu->inst_count++; return AC3DS_X86_HALT;")
        elif 0xB8 <= op <= 0xBF:  # MOV r32, imm32
            if i + 4 > n:
                raise ValueError(f"truncated MOV imm32 at 0x{eip:08x}")
            imm = struct.unpack_from("<I", code, i)[0]
            i += 4
            reg = op - 0xB8
            body.append(f"cpu->gpr[{reg}] = 0x{imm:08x}u; cpu->inst_count++;")
        elif 0x40 <= op <= 0x47:  # INC r32 (preserves CF)
            reg = op - 0x40
            body.append(
                f"cf = cpu->eflags & AC3DS_EFLAG_CF; "
                f"tmp_a = cpu->gpr[{reg}]; tmp_r = tmp_a + 1u; cpu->gpr[{reg}] = tmp_r; "
                f"cpu->eflags = cf | (tmp_r == 0u ? AC3DS_EFLAG_ZF : 0u) "
                f"| ((tmp_r & 0x80000000u) ? AC3DS_EFLAG_SF : 0u) "
                f"| ((tmp_a == 0x7FFFFFFFu) ? AC3DS_EFLAG_OF : 0u); "
                f"cpu->inst_count++;"
            )
        elif 0x48 <= op <= 0x4F:  # DEC r32 (preserves CF)
            reg = op - 0x48
            body.append(
                f"cf = cpu->eflags & AC3DS_EFLAG_CF; "
                f"tmp_a = cpu->gpr[{reg}]; tmp_r = tmp_a - 1u; cpu->gpr[{reg}] = tmp_r; "
                f"cpu->eflags = cf | (tmp_r == 0u ? AC3DS_EFLAG_ZF : 0u) "
                f"| ((tmp_r & 0x80000000u) ? AC3DS_EFLAG_SF : 0u) "
                f"| ((tmp_a == 0x80000000u) ? AC3DS_EFLAG_OF : 0u); "
                f"cpu->inst_count++;"
            )
        elif 0x50 <= op <= 0x57:  # PUSH r32
            reg = op - 0x50
            body.append(
                f"cpu->gpr[AC3DS_REG_ESP] -= 4u; "
                f"if (!ac3ds_guest_mem_write32_le(cpu->mem, cpu->gpr[AC3DS_REG_ESP], cpu->gpr[{reg}])) "
                f"return AC3DS_X86_FAULT_MEM; cpu->inst_count++;"
            )
        elif 0x58 <= op <= 0x5F:  # POP r32
            reg = op - 0x58
            body.append(
                f"if (!ac3ds_guest_mem_read32_le(cpu->mem, cpu->gpr[AC3DS_REG_ESP], &cpu->gpr[{reg}])) "
                f"return AC3DS_X86_FAULT_MEM; cpu->gpr[AC3DS_REG_ESP] += 4u; cpu->inst_count++;"
            )
        elif op in (0x01, 0x29, 0x31, 0x21, 0x09, 0x39, 0x89, 0x8B):
            if i >= n:
                raise ValueError(f"truncated ModRM at 0x{eip:08x}")
            modrm = code[i]
            i += 1
            if (modrm & 0xC0) != 0xC0:
                raise ValueError(f"unsupported non-register ModRM 0x{modrm:02x} at 0x{eip:08x}")
            reg = (modrm >> 3) & 7
            rm = modrm & 7
            if op == 0x89:
                body.append(f"cpu->gpr[{rm}] = cpu->gpr[{reg}]; cpu->inst_count++;")
            elif op == 0x8B:
                body.append(f"cpu->gpr[{reg}] = cpu->gpr[{rm}]; cpu->inst_count++;")
            elif op == 0x01:  # ADD r/m32, r32
                body.append(
                    f"tmp_a = cpu->gpr[{rm}]; tmp_b = cpu->gpr[{reg}]; tmp_r = tmp_a + tmp_b; "
                    f"cpu->gpr[{rm}] = tmp_r; "
                    f"cpu->eflags = (tmp_r < tmp_a ? AC3DS_EFLAG_CF : 0u) "
                    f"| (tmp_r == 0u ? AC3DS_EFLAG_ZF : 0u) "
                    f"| ((tmp_r & 0x80000000u) ? AC3DS_EFLAG_SF : 0u) "
                    f"| (((~(tmp_a ^ tmp_b)) & (tmp_a ^ tmp_r) & 0x80000000u) ? AC3DS_EFLAG_OF : 0u); "
                    f"cpu->inst_count++;"
                )
            elif op in (0x29, 0x39):  # SUB / CMP r/m32, r32
                assign = f"cpu->gpr[{rm}] = tmp_r; " if op == 0x29 else ""
                body.append(
                    f"tmp_a = cpu->gpr[{rm}]; tmp_b = cpu->gpr[{reg}]; tmp_r = tmp_a - tmp_b; "
                    f"{assign}"
                    f"cpu->eflags = (tmp_a < tmp_b ? AC3DS_EFLAG_CF : 0u) "
                    f"| (tmp_r == 0u ? AC3DS_EFLAG_ZF : 0u) "
                    f"| ((tmp_r & 0x80000000u) ? AC3DS_EFLAG_SF : 0u) "
                    f"| (((tmp_a ^ tmp_b) & (tmp_a ^ tmp_r) & 0x80000000u) ? AC3DS_EFLAG_OF : 0u); "
                    f"cpu->inst_count++;"
                )
            else:
                sym = {0x31: "^", 0x21: "&", 0x09: "|"}[op]
                body.append(
                    f"tmp_r = cpu->gpr[{rm}] {sym} cpu->gpr[{reg}]; cpu->gpr[{rm}] = tmp_r; "
                    f"cpu->eflags = (tmp_r == 0u ? AC3DS_EFLAG_ZF : 0u) "
                    f"| ((tmp_r & 0x80000000u) ? AC3DS_EFLAG_SF : 0u); "
                    f"cpu->inst_count++;"
                )
        elif op in (0xEB, 0x74, 0x75):
            if i >= n:
                raise ValueError(f"truncated rel8 branch at 0x{eip:08x}")
            rel = _s8(code[i])
            i += 1
            target = base_eip + i + rel
            labels.add(target)
            if op == 0xEB:
                body.append(f"cpu->inst_count++; goto L_{target:08x};")
            elif op == 0x74:
                body.append(f"cpu->inst_count++; if (cpu->eflags & AC3DS_EFLAG_ZF) goto L_{target:08x};")
            else:
                body.append(f"cpu->inst_count++; if (!(cpu->eflags & AC3DS_EFLAG_ZF)) goto L_{target:08x};")
        elif op == 0xE9:
            if i + 4 > n:
                raise ValueError(f"truncated JMP rel32 at 0x{eip:08x}")
            rel = _s32(struct.unpack_from("<I", code, i)[0])
            i += 4
            target = base_eip + i + rel
            labels.add(target)
            body.append(f"cpu->inst_count++; goto L_{target:08x};")
        else:
            raise ValueError(f"unsupported opcode 0x{op:02x} at 0x{eip:08x}")

        ops.append((eip, body))
        labels.add(base_eip)

    for eip, body in ops:
        if eip in labels:
            lines.append(f"L_{eip:08x}:;")
        for stmt in body:
            lines.append(f"    {stmt}")

    lines.append(f"    cpu->eip = 0x{base_eip + len(code):08x}u;")
    lines.append("    return AC3DS_X86_OK;")
    lines.append("}")
    lines.append("")
    return "\n".join(lines)
