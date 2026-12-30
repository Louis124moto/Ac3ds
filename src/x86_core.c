#include "x86_core.h"

#include <string.h>

void ac3ds_x86_init(ac3ds_x86_cpu_t *cpu,
                    ac3ds_guest_mem_t *mem,
                    uint32_t entry_eip,
                    uint32_t initial_esp) {
    if (cpu == NULL) {
        return;
    }
    memset(cpu, 0, sizeof(*cpu));
    cpu->mem = mem;
    cpu->eip = entry_eip;
    cpu->gpr[AC3DS_REG_ESP] = initial_esp;
    cpu->x87_cw = 0x037Fu;
}

static bool fetch_u8(ac3ds_x86_cpu_t *cpu, uint8_t *out) {
    if (!ac3ds_guest_mem_translate(cpu->mem, cpu->eip, 1u, AC3DS_MEM_EXEC)) {
        return false;
    }
    if (!ac3ds_guest_mem_read8(cpu->mem, cpu->eip, out)) {
        return false;
    }
    cpu->eip += 1u;
    return true;
}

static bool fetch_u32(ac3ds_x86_cpu_t *cpu, uint32_t *out) {
    if (!ac3ds_guest_mem_translate(cpu->mem, cpu->eip, 4u, AC3DS_MEM_EXEC)) {
        return false;
    }
    if (!ac3ds_guest_mem_read32_le(cpu->mem, cpu->eip, out)) {
        return false;
    }
    cpu->eip += 4u;
    return true;
}

static void update_zsf(ac3ds_x86_cpu_t *cpu, uint32_t res) {
    cpu->eflags &= ~(AC3DS_EFLAG_ZF | AC3DS_EFLAG_SF);
    if (res == 0u) {
        cpu->eflags |= AC3DS_EFLAG_ZF;
    }
    if (res & 0x80000000u) {
        cpu->eflags |= AC3DS_EFLAG_SF;
    }
}

static uint32_t alu_add(ac3ds_x86_cpu_t *cpu, uint32_t a, uint32_t b) {
    uint64_t full = (uint64_t)a + (uint64_t)b;
    uint32_t r = (uint32_t)full;
    cpu->eflags &= ~(AC3DS_EFLAG_CF | AC3DS_EFLAG_OF);
    if (full > 0xFFFFFFFFULL) {
        cpu->eflags |= AC3DS_EFLAG_CF;
    }
    if (((~(a ^ b)) & (a ^ r) & 0x80000000u) != 0u) {
        cpu->eflags |= AC3DS_EFLAG_OF;
    }
    update_zsf(cpu, r);
    return r;
}

static uint32_t alu_sub(ac3ds_x86_cpu_t *cpu, uint32_t a, uint32_t b) {
    uint32_t r = a - b;
    cpu->eflags &= ~(AC3DS_EFLAG_CF | AC3DS_EFLAG_OF);
    if (a < b) {
        cpu->eflags |= AC3DS_EFLAG_CF;
    }
    if (((a ^ b) & (a ^ r) & 0x80000000u) != 0u) {
        cpu->eflags |= AC3DS_EFLAG_OF;
    }
    update_zsf(cpu, r);
    return r;
}

static uint32_t alu_logic(ac3ds_x86_cpu_t *cpu, uint32_t r) {
    cpu->eflags &= ~(AC3DS_EFLAG_CF | AC3DS_EFLAG_OF);
    update_zsf(cpu, r);
    return r;
}

ac3ds_x86_status_t ac3ds_x86_run(ac3ds_x86_cpu_t *cpu, uint32_t max_steps) {
    if (cpu == NULL || cpu->mem == NULL) {
        return AC3DS_X86_FAULT_ARG;
    }

    for (uint32_t step = 0; step < max_steps; step++) {
        uint8_t op = 0;
        if (!fetch_u8(cpu, &op)) {
            return AC3DS_X86_FAULT_MEM;
        }
        cpu->last_opcode = op;
        cpu->inst_count++;

        if (op == 0x90u) {
            continue;
        }
        if (op == 0xF4u || op == 0xCCu) {
            return AC3DS_X86_HALT;
        }
        if (op >= 0xB8u && op <= 0xBFu) {
            uint32_t imm = 0;
            if (!fetch_u32(cpu, &imm)) return AC3DS_X86_FAULT_MEM;
            cpu->gpr[op - 0xB8u] = imm;
            continue;
        }
        if (op >= 0x40u && op <= 0x47u) {
            uint32_t reg = op - 0x40u;
            uint32_t cf = cpu->eflags & AC3DS_EFLAG_CF;
            cpu->gpr[reg] = alu_add(cpu, cpu->gpr[reg], 1u);
            cpu->eflags = (cpu->eflags & ~AC3DS_EFLAG_CF) | cf;
            continue;
        }
        if (op >= 0x48u && op <= 0x4Fu) {
            uint32_t reg = op - 0x48u;
            uint32_t cf = cpu->eflags & AC3DS_EFLAG_CF;
            cpu->gpr[reg] = alu_sub(cpu, cpu->gpr[reg], 1u);
            cpu->eflags = (cpu->eflags & ~AC3DS_EFLAG_CF) | cf;
            continue;
        }
        if (op >= 0x50u && op <= 0x57u) {
            uint32_t val = cpu->gpr[op - 0x50u];
            cpu->gpr[AC3DS_REG_ESP] -= 4u;
            if (!ac3ds_guest_mem_write32_le(cpu->mem, cpu->gpr[AC3DS_REG_ESP], val)) {
                return AC3DS_X86_FAULT_MEM;
            }
            continue;
        }
        if (op >= 0x58u && op <= 0x5Fu) {
            uint32_t val = 0;
            if (!ac3ds_guest_mem_read32_le(cpu->mem, cpu->gpr[AC3DS_REG_ESP], &val)) {
                return AC3DS_X86_FAULT_MEM;
            }
            cpu->gpr[AC3DS_REG_ESP] += 4u;
            cpu->gpr[op - 0x58u] = val;
            continue;
        }
        if (op == 0xC3u) {
            uint32_t ret = 0;
            if (!ac3ds_guest_mem_read32_le(cpu->mem, cpu->gpr[AC3DS_REG_ESP], &ret)) {
                return AC3DS_X86_FAULT_MEM;
            }
            cpu->gpr[AC3DS_REG_ESP] += 4u;
            cpu->eip = ret;
            continue;
        }
        if (op == 0xE8u) {
            uint32_t rel = 0;
            if (!fetch_u32(cpu, &rel)) return AC3DS_X86_FAULT_MEM;
            cpu->gpr[AC3DS_REG_ESP] -= 4u;
            if (!ac3ds_guest_mem_write32_le(cpu->mem, cpu->gpr[AC3DS_REG_ESP], cpu->eip)) {
                return AC3DS_X86_FAULT_MEM;
            }
            cpu->eip += (uint32_t)(int32_t)rel;
            continue;
        }
        if (op == 0xE9u) {
            uint32_t rel = 0;
            if (!fetch_u32(cpu, &rel)) return AC3DS_X86_FAULT_MEM;
            cpu->eip += (uint32_t)(int32_t)rel;
            continue;
        }
        if (op == 0xEBu || op == 0x74u || op == 0x75u) {
            uint8_t rel8 = 0;
            if (!fetch_u8(cpu, &rel8)) return AC3DS_X86_FAULT_MEM;
            bool take = (op == 0xEBu) ||
                        (op == 0x74u && (cpu->eflags & AC3DS_EFLAG_ZF)) ||
                        (op == 0x75u && !(cpu->eflags & AC3DS_EFLAG_ZF));
            if (take) {
                cpu->eip += (uint32_t)(int32_t)(int8_t)rel8;
            }
            continue;
        }
        if (op == 0x89u || op == 0x8Bu ||
            op == 0x01u || op == 0x29u || op == 0x31u ||
            op == 0x21u || op == 0x09u || op == 0x39u) {
            uint8_t modrm = 0;
            if (!fetch_u8(cpu, &modrm)) return AC3DS_X86_FAULT_MEM;
            if ((modrm & 0xC0u) != 0xC0u) {
                return AC3DS_X86_FAULT_OPCODE;
            }
            uint32_t reg = (modrm >> 3) & 7u;
            uint32_t rm = modrm & 7u;
            switch (op) {
                case 0x89u: cpu->gpr[rm] = cpu->gpr[reg]; break;
                case 0x8Bu: cpu->gpr[reg] = cpu->gpr[rm]; break;
                case 0x01u: cpu->gpr[rm] = alu_add(cpu, cpu->gpr[rm], cpu->gpr[reg]); break;
                case 0x29u: cpu->gpr[rm] = alu_sub(cpu, cpu->gpr[rm], cpu->gpr[reg]); break;
                case 0x39u: (void)alu_sub(cpu, cpu->gpr[rm], cpu->gpr[reg]); break;
                case 0x31u: cpu->gpr[rm] = alu_logic(cpu, cpu->gpr[rm] ^ cpu->gpr[reg]); break;
                case 0x21u: cpu->gpr[rm] = alu_logic(cpu, cpu->gpr[rm] & cpu->gpr[reg]); break;
                case 0x09u: cpu->gpr[rm] = alu_logic(cpu, cpu->gpr[rm] | cpu->gpr[reg]); break;
                default: return AC3DS_X86_FAULT_OPCODE;
            }
            continue;
        }

        return AC3DS_X86_FAULT_OPCODE;
    }

    return AC3DS_X86_BUDGET;
}
