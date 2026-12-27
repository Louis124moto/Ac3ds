#pragma once
#include <cstdint>
#include <cstddef>

// ============================================================
//  HLE (High-Level Emulation) Stub System
//  - Logs every stub call with maximum detail
//  - Thread-safe (mutex-protected)
//  - Produces TSV statistics files
// ============================================================

namespace hle {

// Initialize the HLE subsystem.
//   log_dir: where to write TSV stats files (e.g. "/sdcard/Download/ac2port/logs")
//   tag:     unique suffix for this run (e.g. "006")
void init(const char* log_dir, const char* tag);

// Finalize: write stats to files, close them.
void shutdown();

// Called from resolve_symbol() when dlsym fails.
// Returns a valid function pointer (the universal stub).
void* resolve(const char* mangled_name);

// Return the universal stub function pointer.
void* universal_stub();

// --- Manual stats access (for main.cpp summary) ---
void dump_stats();
void record_call(const char* mangled_name);

} // namespace hle

// ============================================================
//  Real implementation dispatcher
//  Called BEFORE the default stub, for known symbols.
//  Returns true if it handled the call, false otherwise.
// ============================================================
namespace hle {
    bool dispatch_real(const char* mangled_name,
                   uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3,
                   uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7,
                   uint64_t* out_return);
}

namespace hle {
    void set_touch_buttons(uint64_t mask);
    void set_gamepad_buttons(uint64_t mask);
    void set_touch_axes(float lx, float ly, float rx, float ry);
    void set_gamepad_axes(float lx, float ly, float rx, float ry);
}
