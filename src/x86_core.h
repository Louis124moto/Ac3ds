#ifndef AC3DS_X86_CORE_H
#define AC3DS_X86_CORE_H

#include "guest_mem.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Clean-room x86-32 CPU state & bring-up reference interpreter.
 * Serves two roles in Ac3ds:
 *   1. ARMv6K feasibility/differential-oracle baseline executing real x86-32 bytes
 *      from bounded ac3ds_guest_mem_t (see docs/REUSE_ANALYSIS.md §3.1 & §5).
 *   2. Minimal cold-stub fallback specification for the future AOT lifter. */

enum {
    AC3DS_REG_EAX = 0,
    AC3DS_REG_ECX = 1,
    AC3DS_REG_EDX = 2,
    AC3DS_REG_EBX = 3,
    AC3DS_REG_ESP = 4,
    AC3DS_REG_EBP = 5,
    AC3DS_REG_ESI = 6,
    AC3DS_REG_EDI = 7
};

#define AC3DS_EFLAG_CF (1u << 0)
#define AC3DS_EFLAG_ZF (1u << 6)
#define AC3DS_EFLAG_SF (1u << 7)
#define AC3DS_EFLAG_OF (1u << 11)

typedef enum ac3ds_x86_status {
    AC3DS_X86_OK = 0,
    AC3DS_X86_HALT = 1,
    AC3DS_X86_BUDGET = 2,
    AC3DS_X86_FAULT_MEM = -1,
    AC3DS_X86_FAULT_OPCODE = -2,
    AC3DS_X86_FAULT_ARG = -3
} ac3ds_x86_status_t;

typedef struct ac3ds_x86_cpu {
    uint32_t gpr[8];
    uint32_t eip;
    uint32_t eflags;
    double st[8];      /* host-double approximation of x87 stack */
    uint8_t x87_top;
    uint16_t x87_cw;
    uint16_t x87_sw;
    uint64_t inst_count;
    uint8_t last_opcode;
    ac3ds_guest_mem_t *mem;
} ac3ds_x86_cpu_t;

void ac3ds_x86_init(ac3ds_x86_cpu_t *cpu,
                    ac3ds_guest_mem_t *mem,
                    uint32_t entry_eip,
                    uint32_t initial_esp);

/* Executes up to `max_steps` x86-32 instructions.
 * Supported core subset:
 *   NOP (0x90), HLT (0xF4), INT3 (0xCC),
 *   MOV r32, imm32 (0xB8..0xBF), MOV r32, r32 (0x89/0x8B /r mod=11),
 *   ADD/SUB/XOR/AND/OR/CMP r32, r32 (0x01,0x29,0x31,0x21,0x09,0x39 mod=11),
 *   PUSH r32 (0x50..0x57), POP r32 (0x58..0x5F),
 *   CALL rel32 (0xE8), RET (0xC3),
 *   JMP rel8/rel32 (0xEB/0xE9), JE/JNE rel8 (0x74/0x75),
 *   INC/DEC r32 (0x40..0x4F). */
ac3ds_x86_status_t ac3ds_x86_run(ac3ds_x86_cpu_t *cpu, uint32_t max_steps);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_X86_CORE_H */
