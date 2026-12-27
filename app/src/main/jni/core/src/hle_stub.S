// ============================================================
//  AArch64 HLE stub entry point
//
//  The PLT (in main.elf) does:
//      adrp  x16, slot@page
//      ldr   x17, [x16, slot@pageoff]
//      br    x17
//
//  When we write the address of our per-symbol trampoline into
//  the PLT slot, the trampoline is called with all argument
//  registers intact (x0..x7) and x16 still pointing at the slot.
//
//  The trampoline's job:
//      1. Load the symbol index (immediate) into x16
//      2. Branch to hle_common_stub
//
//  hle_common_stub then:
//      1. Save all argument registers (x0..x7) + x16 (sym_idx)
//      2. Call hle_log_call(sym_idx, a0..a7)
//      3. Restore argument registers
//      4. Zero x0 (return ResultSuccess = 0)
//      5. Return via x30 (LR)
//
//  Stack alignment: AArch64 requires SP 16-byte aligned.
//  We save 16 slots (128 bytes) — aligned.
// ============================================================

    .text
    .global hle_common_stub
    .type   hle_common_stub, %function

    .text
    .global hle_common_stub
    .type   hle_common_stub, %function

hle_common_stub:
    stp     x29, x30, [sp, #-160]!
    mov     x29, sp
    stp     x0,  x1,  [sp, #16]
    stp     x2,  x3,  [sp, #32]
    stp     x4,  x5,  [sp, #48]
    stp     x6,  x7,  [sp, #64]
    stp     x16, x17, [sp, #80]
    str     x18,      [sp, #96]     // preserve guest x18

    ldr     x0, [sp, #80]           // sym_idx
    ldr     x1, [sp, #16]           // a0
    ldr     x2, [sp, #24]           // a1
    ldr     x3, [sp, #32]           // a2
    ldr     x4, [sp, #40]           // a3
    ldr     x5, [sp, #48]           // a4
    ldr     x6, [sp, #56]           // a5
    ldr     x7, [sp, #64]           // a6
    ldr     x8, [sp, #72]           // a7

    bl      hle_log_call
    mov     x9, x0                  // preserve thread return value safely in x9

    // Epilogue: restore saved registers
    ldr     x18,      [sp, #96]     // restore guest x18
    ldp     x16, x17, [sp, #80]
    ldp     x6,  x7,  [sp, #64]
    ldp     x4,  x5,  [sp, #48]
    ldp     x2,  x3,  [sp, #32]
    ldr     x1,       [sp, #24]

    mov     x0, x9

    ldp     x29, x30, [sp], #160
    ret

    .size hle_common_stub, . - hle_common_stub

// ============================================================
//  Trampoline generator — inline
//
//  Each trampoline is 16 bytes:
//      movz    x16, #<idx_low16>, lsl #0
//      movk    x16, #<idx_hi16>, lsl #16
//      b       hle_common_stub      (26-bit signed offset)
//      nop
//
//  We generate these at runtime from C++ (see make_trampoline below).
//  This file only defines the common stub; the trampoline builder
//  lives in hle.cpp (added later).
// ============================================================

    .global hle_stub_default
    .type   hle_stub_default, %function
hle_stub_default:
    // Fallback if a symbol was resolved to this: just return 0.
    // It will NOT be logged (no sym_idx).
    mov     x0, #0
    ret
    .size hle_stub_default, . - hle_stub_default

    .section .note.GNU-stack,"",%progbits
