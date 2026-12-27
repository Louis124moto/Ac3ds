#include "maxwell_spv.h"
#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <cstdio>

namespace maxwell_spv {

static constexpr uint32_t SPV_MAGIC = 0x07230203u;
static constexpr uint32_t SPV_VER_1_0 = 0x00010000u;

enum SpvOp : uint16_t {
    OpExtInstImport = 11, OpExtInst = 12, OpMemoryModel = 14, OpEntryPoint = 15,
    OpExecutionMode = 16, OpCapability = 17, OpTypeVoid = 19, OpTypeBool = 20,
    OpTypeInt = 21, OpTypeFloat = 22, OpTypeVector = 23, OpTypeImage = 25,
    OpTypeSampledImage = 27, OpTypeArray = 28, OpTypeStruct = 30, OpTypePointer = 32,
    OpTypeFunction = 33, OpConstantTrue = 41, OpConstantFalse = 42, OpConstant = 43,
    OpFunction = 54, OpFunctionEnd = 56, OpVariable = 59, OpLoad = 61, OpStore = 62,
    OpAccessChain = 65, OpDecorate = 71, OpMemberDecorate = 72,
    OpCompositeConstruct = 80, OpCompositeExtract = 81, OpImageSampleImplicitLod = 87,
    OpConvertFToS = 110, OpConvertSToF = 111, OpConvertUToF = 112, OpBitcast = 124,
    OpFNegate = 127, OpIAdd = 128, OpFAdd = 129, OpIMul = 132, OpFMul = 133, OpFDiv = 136,
    OpLogicalNot = 168, OpSelect = 169, OpIEqual = 170, OpINotEqual = 171,
    OpSGreaterThan = 173, OpSGreaterThanEqual = 175, OpSLessThan = 177, OpSLessThanEqual = 179,
    OpFOrdEqual = 180, OpFUnordNotEqual = 183, OpFOrdLessThan = 184,
    OpFOrdGreaterThan = 186, OpFOrdLessThanEqual = 188, OpFOrdGreaterThanEqual = 190,
    OpShiftRightLogical = 194, OpShiftLeftLogical = 196,
    OpBitwiseOr = 197, OpBitwiseXor = 198, OpBitwiseAnd = 199,
    OpSelectionMerge = 247, OpLabel = 248, OpBranch = 249, OpBranchConditional = 250,
    OpKill = 252, OpReturn = 253
};

enum GlslOp : uint32_t {
    GLSL_RoundEven = 2, GLSL_Trunc = 3, GLSL_FAbs = 4,
    GLSL_Floor = 8, GLSL_Ceil = 9,
    GLSL_Sin = 13, GLSL_Cos = 14, GLSL_Exp2 = 29,
    GLSL_Log2 = 30, GLSL_Sqrt = 31, GLSL_InverseSqrt = 32,
    GLSL_FMin = 37, GLSL_FMax = 40, GLSL_FClamp = 43
};

static inline uint32_t f2u(float v) { uint32_t u; memcpy(&u, &v, 4); return u; }

struct SpvMod {
    uint32_t exec_model = 0;
    uint32_t next_id = 1;
    std::vector<uint32_t> ext_imports, entry_iface, decorations, types_consts, globals, func_vars, body;
    uint32_t id_glsl = 0, id_main = 0;
    uint32_t t_void = 0, t_fn_void = 0, t_bool = 0, t_u32 = 0, t_i32 = 0, t_f32 = 0;
    uint32_t t_v2f = 0, t_v3f = 0, t_v4f = 0, t_v4i = 0, t_img2d = 0, t_simg2d = 0, t_img3d = 0, t_simg3d = 0;
    uint32_t c_true = 0, c_false = 0;
    uint32_t ubo_arr_type = 0, ubo_struct_type = 0;

    std::unordered_map<uint64_t, uint32_t> ptr_types;
    std::unordered_map<uint32_t, uint32_t> consts_u32, consts_i32, consts_f32;
    std::unordered_map<uint32_t, uint32_t> ubo_vars, tex_vars, tex3d_vars;
    uint32_t used_ubo_mask = 0, used_tex_mask = 0;

    uint32_t alloc() { return next_id++; }

    static void emit(std::vector<uint32_t>& buf, uint16_t op, std::initializer_list<uint32_t> args) {
        buf.push_back((((uint32_t)args.size() + 1u) << 16) | (uint32_t)op);
        buf.insert(buf.end(), args.begin(), args.end());
    }
    static void emit_vec(std::vector<uint32_t>& buf, uint16_t op, const std::vector<uint32_t>& args) {
        buf.push_back((((uint32_t)args.size() + 1u) << 16) | (uint32_t)op);
        buf.insert(buf.end(), args.begin(), args.end());
    }
    static void pack_str(std::vector<uint32_t>& dst, const char* s) {
        size_t len = strlen(s) + 1;
        size_t nw = (len + 3) / 4;
        for (size_t i = 0; i < nw; i++) {
            uint32_t w = 0;
            for (size_t b = 0; b < 4; b++) {
                size_t idx = i * 4 + b;
                if (idx < len) w |= ((uint32_t)(uint8_t)s[idx]) << (b * 8);
            }
            dst.push_back(w);
        }
    }

    void init(uint32_t em) {
        exec_model = em;
        id_glsl = alloc();
        {
            std::vector<uint32_t> a = {id_glsl};
            pack_str(a, "GLSL.std.450");
            emit_vec(ext_imports, OpExtInstImport, a);
        }
        id_main = alloc();
        t_void = alloc(); emit(types_consts, OpTypeVoid, {t_void});
        t_fn_void = alloc(); emit(types_consts, OpTypeFunction, {t_fn_void, t_void});
        t_bool = alloc(); emit(types_consts, OpTypeBool, {t_bool});
        t_u32 = alloc(); emit(types_consts, OpTypeInt, {t_u32, 32, 0});
        t_i32 = alloc(); emit(types_consts, OpTypeInt, {t_i32, 32, 1});
        t_f32 = alloc(); emit(types_consts, OpTypeFloat, {t_f32, 32});
        t_v2f = alloc(); emit(types_consts, OpTypeVector, {t_v2f, t_f32, 2});
        t_v3f = alloc(); emit(types_consts, OpTypeVector, {t_v3f, t_f32, 3});
        t_v4f = alloc(); emit(types_consts, OpTypeVector, {t_v4f, t_f32, 4});
        t_v4i = alloc(); emit(types_consts, OpTypeVector, {t_v4i, t_i32, 4});
        c_true = alloc(); emit(types_consts, OpConstantTrue, {t_bool, c_true});
        c_false = alloc(); emit(types_consts, OpConstantFalse, {t_bool, c_false});
        t_img2d = alloc(); emit(types_consts, OpTypeImage, {t_img2d, t_f32, 1, 0, 0, 0, 1, 0});
        t_simg2d = alloc(); emit(types_consts, OpTypeSampledImage, {t_simg2d, t_img2d});
        t_img3d = alloc(); emit(types_consts, OpTypeImage, {t_img3d, t_f32, 2, 0, 0, 0, 1, 0});
        t_simg3d = alloc(); emit(types_consts, OpTypeSampledImage, {t_simg3d, t_img3d});
    }

    uint32_t ptr_type(uint32_t sc, uint32_t base_t) {
        uint64_t k = ((uint64_t)sc << 32) | (uint64_t)base_t;
        auto it = ptr_types.find(k);
        if (it != ptr_types.end()) return it->second;
        uint32_t tid = alloc();
        emit(types_consts, OpTypePointer, {tid, sc, base_t});
        ptr_types[k] = tid;
        return tid;
    }

    uint32_t const_u32(uint32_t v) {
        auto it = consts_u32.find(v);
        if (it != consts_u32.end()) return it->second;
        uint32_t cid = alloc();
        emit(types_consts, OpConstant, {t_u32, cid, v});
        consts_u32[v] = cid;
        return cid;
    }
    uint32_t const_i32(int32_t sv) {
        uint32_t v = (uint32_t)sv;
        auto it = consts_i32.find(v);
        if (it != consts_i32.end()) return it->second;
        uint32_t cid = alloc();
        emit(types_consts, OpConstant, {t_i32, cid, v});
        consts_i32[v] = cid;
        return cid;
    }
    uint32_t const_f32_bits(uint32_t bits) {
        auto it = consts_f32.find(bits);
        if (it != consts_f32.end()) return it->second;
        uint32_t cid = alloc();
        emit(types_consts, OpConstant, {t_f32, cid, bits});
        consts_f32[bits] = cid;
        return cid;
    }
    uint32_t const_f32(float v) { return const_f32_bits(f2u(v)); }

    uint32_t get_ubo_var(uint32_t bank) {
        auto it = ubo_vars.find(bank);
        if (it != ubo_vars.end()) return it->second;
        if (!ubo_struct_type) {
            uint32_t c1024 = const_u32(1024);
            ubo_arr_type = alloc();
            emit(types_consts, OpTypeArray, {ubo_arr_type, t_v4f, c1024});
            emit(decorations, OpDecorate, {ubo_arr_type, 6, 16}); // ArrayStride 16
            ubo_struct_type = alloc();
            emit(types_consts, OpTypeStruct, {ubo_struct_type, ubo_arr_type});
            emit(decorations, OpDecorate, {ubo_struct_type, 2}); // Block
            emit(decorations, OpMemberDecorate, {ubo_struct_type, 0, 35, 0}); // Offset 0
        }
        uint32_t pt = ptr_type(2, ubo_struct_type);
        uint32_t vid = alloc();
        emit(globals, OpVariable, {pt, vid, 2});
        uint32_t binding = (bank >= 3 && bank <= 14) ? (bank - 3) : 0u;
        if (bank >= 3 && (bank - 3) < 16) used_ubo_mask |= (1u << (bank - 3));
        emit(decorations, OpDecorate, {vid, 34, (exec_model == 0) ? 0u : 1u});
        emit(decorations, OpDecorate, {vid, 33, binding});
        ubo_vars[bank] = vid;
        return vid;
    }

    uint32_t get_tex_var(uint32_t slot) {
        auto it = tex_vars.find(slot);
        if (it != tex_vars.end()) return it->second;
        uint32_t pt = ptr_type(0, t_simg2d);
        uint32_t vid = alloc();
        emit(globals, OpVariable, {pt, vid, 0});
        emit(decorations, OpDecorate, {vid, 34, (exec_model == 0) ? 0u : 1u});
        emit(decorations, OpDecorate, {vid, 33, 16u + slot});
        if (slot < 16) used_tex_mask |= (1u << slot);
        tex_vars[slot] = vid;
        return vid;
    }
    uint32_t get_tex3d_var(uint32_t slot) {
        auto it = tex3d_vars.find(slot);
        if (it != tex3d_vars.end()) return it->second;
        uint32_t pt = ptr_type(0, t_simg3d);
        uint32_t vid = alloc();
        emit(globals, OpVariable, {pt, vid, 0});
        emit(decorations, OpDecorate, {vid, 34, (exec_model == 0) ? 0u : 1u});
        emit(decorations, OpDecorate, {vid, 33, 32u + slot});
        if (slot < 16) used_tex_mask |= (1u << slot);
        tex3d_vars[slot] = vid;
        return vid;
    }

    uint32_t add_io_var(uint32_t sc, uint32_t base_t, int loc, int builtin, bool flat) {
        uint32_t pt = ptr_type(sc, base_t);
        uint32_t vid = alloc();
        emit(globals, OpVariable, {pt, vid, sc});
        entry_iface.push_back(vid);
        if (builtin >= 0) emit(decorations, OpDecorate, {vid, 11, (uint32_t)builtin});
        else if (loc >= 0) emit(decorations, OpDecorate, {vid, 30, (uint32_t)loc});
        if (flat && sc == 1) emit(decorations, OpDecorate, {vid, 14});
        return vid;
    }

    std::vector<uint32_t> finalize() {
        std::vector<uint32_t> out = {SPV_MAGIC, SPV_VER_1_0, 0x00414332u, next_id, 0u};
        emit(out, OpCapability, {1});
        out.insert(out.end(), ext_imports.begin(), ext_imports.end());
        emit(out, OpMemoryModel, {0, 1});
        {
            std::vector<uint32_t> ep = {exec_model, id_main};
            pack_str(ep, "main");
            ep.insert(ep.end(), entry_iface.begin(), entry_iface.end());
            emit_vec(out, OpEntryPoint, ep);
        }
        if (exec_model == 4) emit(out, OpExecutionMode, {id_main, 7});
        out.insert(out.end(), decorations.begin(), decorations.end());
        out.insert(out.end(), types_consts.begin(), types_consts.end());
        out.insert(out.end(), globals.begin(), globals.end());
        emit(out, OpFunction, {t_void, id_main, 0, t_fn_void});
        out.push_back(body[0]);
        out.push_back(body[1]);
        out.insert(out.end(), func_vars.begin(), func_vars.end());
        out.insert(out.end(), body.begin() + 2, body.end());
        emit(out, OpFunctionEnd, {});
        return out;
    }
};

struct Insn {
    int idx;
    uint32_t off;
    uint32_t hi;
    uint32_t lo;
};

CompileResult compile_nvn_shader(const void* data_ptr, const void* ctrl_ptr, Stage expected_stage) {
    CompileResult res;
    if (!data_ptr) return res;

    const uint8_t* raw = (const uint8_t*)data_ptr;
    const uint32_t* uc = (const uint32_t*)data_ptr;
    bool has_hdr = (uc[0] == 0x12345678u);
    uint32_t sph[20] = {};
    if (has_hdr) memcpy(sph, uc + 12, 80);
    uint32_t sph0 = has_hdr ? sph[0] : uc[0];

    Stage stage = expected_stage;
    if (has_hdr) {
        uint32_t st_bits = (sph0 >> 10) & 0xFu;
        if (st_bits == 1) stage = Stage::Vertex;
        else if (st_bits == 5) stage = Stage::Fragment;
    }
    res.stage = stage;

    uint32_t code_sz = 0, const_sz = 0, const_off = 0, alloc_sz = 0;
    if (ctrl_ptr) {
        const uint8_t* cb = (const uint8_t*)ctrl_ptr;
        if (*(const uint32_t*)cb == 0x98761234u) {
            code_sz = *(const uint32_t*)(cb + 0x6f8);
            const_sz = *(const uint32_t*)(cb + 0x6fc);
            const_off = *(const uint32_t*)(cb + 0x700);
            alloc_sz = *(const uint32_t*)(cb + 0x704);
        }
    }
    uint32_t sass_off = has_hdr ? 0x80u : 0x0u;
    uint32_t sass_end = (has_hdr ? 0x30u : 0x0u) + code_sz;
    if (code_sz == 0) {
        // Safe fallback scanner if ctrl_ptr was null
        uint32_t max_fwd = sass_off;
        sass_end = sass_off;
        for (uint32_t off = sass_off; off + 32 <= sass_off + 16384; off += 32) {
            bool all_zero = true;
            for (int w = 0; w < 8; w++) {
                if (*(const uint32_t*)(raw + off + w * 4) != 0) { all_zero = false; break; }
            }
            if (all_zero) break;
            sass_end = off + 32;
            for (int s = 1; s <= 3; s++) {
                uint32_t lo = *(const uint32_t*)(raw + off + s * 8);
                uint32_t hi = *(const uint32_t*)(raw + off + s * 8 + 4);
                if ((hi >> 20) == 0xe24) {
                    int32_t s24 = (int32_t)(((hi & 0xfffu) << 12) | (lo >> 20));
                    if (s24 & 0x800000) s24 |= 0xff000000;
                    uint32_t tgt = off + s * 8 + 8 + (uint32_t)s24;
                    if ((tgt & 31u) == 0u) tgt += 8u;
                    if (tgt > max_fwd && tgt < sass_off + 16384) max_fwd = tgt;
                }
            }
            // If past max forward target and saw BRA -8/-16 self/exit loop
            if (off >= max_fwd) {
                uint32_t lo3 = *(const uint32_t*)(raw + off + 24);
                uint32_t hi3 = *(const uint32_t*)(raw + off + 28);
                if ((hi3 >> 16) == 0x50b0 || (hi3 >> 20) == 0xe24) {
                    // check if any instruction in this bundle was BRA backward
                    bool has_back_bra = false;
                    for (int s = 1; s <= 3; s++) {
                        uint32_t lo = *(const uint32_t*)(raw + off + s * 8);
                        uint32_t hi = *(const uint32_t*)(raw + off + s * 8 + 4);
                        if ((hi >> 20) == 0xe24) {
                            int32_t s24 = (int32_t)(((hi & 0xfffu) << 12) | (lo >> 20));
                            if (s24 & 0x800000) s24 |= 0xff000000;
                            if (s24 < 0) has_back_bra = true;
                        }
                    }
                    if (has_back_bra) break;
                }
            }
        }
    }

    std::vector<uint32_t> const_words;
    if (const_sz >= 4 && const_sz <= 65536) {
        uint32_t cw_off = (const_off >= sass_end && (alloc_sz == 0 || const_off + const_sz <= alloc_sz)) ? const_off : sass_end;
        for (uint32_t i = 0; i + 4 <= const_sz; i += 4) {
            uint32_t w = 0;
            memcpy(&w, raw + cw_off + i, 4);
            const_words.push_back(w);
        }
        static int s_c1_log = 0;
        if (s_c1_log < 16) {
            s_c1_log++;
            std::fprintf(stderr, "[SPV-C1 #%d] st=%d code=0x%x sass_end=0x%x coff=0x%x used=0x%x csz=0x%x w0=0x%08x w1=0x%08x w2=0x%08x w3=0x%08x\n",
                         s_c1_log, (int)stage, code_sz, sass_end, const_off, cw_off, const_sz,
                         const_words.size() > 0 ? const_words[0] : 0u,
                         const_words.size() > 1 ? const_words[1] : 0u,
                         const_words.size() > 2 ? const_words[2] : 0u,
                         const_words.size() > 3 ? const_words[3] : 0u);
            std::fflush(stderr);
        }
    }

    std::vector<Insn> insns;
    for (uint32_t b = sass_off; b + 32 <= sass_end; b += 32) {
        for (int s = 1; s <= 3; s++) {
            uint32_t ioff = b + (uint32_t)s * 8u;
            uint32_t lo = 0, hi = 0;
            memcpy(&lo, raw + ioff, 4);
            memcpy(&hi, raw + ioff + 4, 4);
            insns.push_back({(int)insns.size(), ioff, hi, lo});
        }
    }

    SpvMod mod;
    mod.init((uint32_t)stage);

    std::unordered_map<uint32_t, uint32_t> gpr_vars, pred_vars;
    auto get_gpr_var = [&](uint32_t r) -> uint32_t {
        if (r == 255) return 0;
        auto it = gpr_vars.find(r);
        if (it != gpr_vars.end()) return it->second;
        uint32_t vid = mod.alloc();
        SpvMod::emit(mod.func_vars, OpVariable, {mod.ptr_type(7, mod.t_u32), vid, 7});
        gpr_vars[r] = vid;
        return vid;
    };
    auto get_pred_var = [&](uint32_t p) -> uint32_t {
        if (p >= 7) return 0;
        auto it = pred_vars.find(p);
        if (it != pred_vars.end()) return it->second;
        uint32_t vid = mod.alloc();
        SpvMod::emit(mod.func_vars, OpVariable, {mod.ptr_type(7, mod.t_bool), vid, 7});
        pred_vars[p] = vid;
        return vid;
    };

    std::unordered_map<int, uint32_t> in_attrs, out_attrs;
    uint32_t out_pos = 0, in_fragcoord = 0, in_frontfacing = 0, in_vtx_id = 0, in_inst_id = 0;
    if (stage == Stage::Vertex) out_pos = mod.add_io_var(3, mod.t_v4f, -1, 0, false);

    std::unordered_set<int> int_locs;
    if (stage == Stage::Vertex) {
        std::unordered_map<uint32_t, int> ald_dst_loc;
        for (const auto& ins : insns) {
            uint32_t hi12 = ins.hi >> 20;
            uint32_t rd = ins.lo & 0xffu, ra = (ins.lo >> 8) & 0xffu, rb = (ins.lo >> 20) & 0xffu, rc = (ins.hi >> 7) & 0xffu;
            if (hi12 == 0xefd) {
                uint32_t aoff = (ins.lo >> 20) & 0x3ffu;
                if (aoff >= 0x80 && aoff < 0x200) ald_dst_loc[rd] = (int)((aoff - 0x80) >> 4);
                else ald_dst_loc.erase(rd);
            } else if (hi12 == 0x5c9) {
                if (ald_dst_loc.count(rb)) ald_dst_loc[rd] = ald_dst_loc[rb];
                else ald_dst_loc.erase(rd);
            } else if (hi12 == 0x5cb) {
                if (ald_dst_loc.count(rb)) int_locs.insert(ald_dst_loc[rb]);
                ald_dst_loc.erase(rd);
            } else if (hi12 == 0x360 || hi12 == 0x384 || hi12 == 0xef9) {
                if (ald_dst_loc.count(ra)) int_locs.insert(ald_dst_loc[ra]);
                ald_dst_loc.erase(rd);
            } else if (hi12 == 0x362) {
                if (ald_dst_loc.count(rc)) int_locs.insert(ald_dst_loc[rc]);
                ald_dst_loc.erase(rd);
            } else if (hi12 == 0x5b6 || hi12 == 0x4b6 || hi12 == 0x374) {
                if (ald_dst_loc.count(ra)) int_locs.insert(ald_dst_loc[ra]);
                if (ald_dst_loc.count(rb)) int_locs.insert(ald_dst_loc[rb]);
            } else if (hi12 == 0x5c1 || hi12 == 0x5c4 || hi12 == 0x5b5 || hi12 == 0x4b4) {
                if (ald_dst_loc.count(ra)) int_locs.insert(ald_dst_loc[ra]);
                if (ald_dst_loc.count(rb)) int_locs.insert(ald_dst_loc[rb]);
                ald_dst_loc.erase(rd);
            } else if (hi12 != 0xeff && hi12 != 0xe24 && hi12 != 0xe30 && hi12 != 0xe33 &&
                       hi12 != 0x50b && hi12 != 0xf0f && hi12 != 0xe29 && hi12 != 0x50e &&
                       hi12 != 0x5bb && hi12 != 0x4bb && hi12 != 0x36b) {
                ald_dst_loc.erase(rd);
            }
        }
    }
    for (int l : int_locs) if (l >= 0 && l < 16) res.int_attr_mask |= (1u << l);

    auto get_in_attr = [&](int loc, bool as_int) -> uint32_t {
        if (loc >= 0 && loc < 16 && stage == Stage::Vertex) res.input_attr_mask |= (1u << loc);
        auto it = in_attrs.find(loc);
        if (it != in_attrs.end()) return it->second;
        uint32_t vid = mod.add_io_var(1, as_int ? mod.t_v4i : mod.t_v4f, loc, -1, stage == Stage::Fragment && as_int);
        in_attrs[loc] = vid;
        return vid;
    };
    auto get_out_attr = [&](int loc) -> uint32_t {
        if (loc >= 0 && loc < 8 && stage == Stage::Fragment) res.output_rt_mask |= (1u << loc);
        auto it = out_attrs.find(loc);
        if (it != out_attrs.end()) return it->second;
        uint32_t vid = mod.add_io_var(3, mod.t_v4f, loc, -1, false);
        out_attrs[loc] = vid;
        return vid;
    };
    auto get_fragcoord = [&]() { if (!in_fragcoord) in_fragcoord = mod.add_io_var(1, mod.t_v4f, -1, 15, false); return in_fragcoord; };
    auto get_frontfacing = [&]() { if (!in_frontfacing) in_frontfacing = mod.add_io_var(1, mod.t_bool, -1, 17, false); return in_frontfacing; };
    auto get_vtx_id = [&]() { if (!in_vtx_id) in_vtx_id = mod.add_io_var(1, mod.t_i32, -1, 42, false); return in_vtx_id; };
    auto get_inst_id = [&]() { if (!in_inst_id) in_inst_id = mod.add_io_var(1, mod.t_i32, -1, 43, false); return in_inst_id; };

    auto emit_op = [&](uint16_t op, uint32_t res_t, std::initializer_list<uint32_t> args) -> uint32_t {
        if (res_t != 0) {
            uint32_t rid = mod.alloc();
            std::vector<uint32_t> v = {res_t, rid};
            v.insert(v.end(), args.begin(), args.end());
            SpvMod::emit_vec(mod.body, op, v);
            return rid;
        }
        SpvMod::emit(mod.body, op, args);
        return 0;
    };
    auto read_u32 = [&](uint32_t r) -> uint32_t {
        return (r == 255) ? mod.const_u32(0) : emit_op(OpLoad, mod.t_u32, {get_gpr_var(r)});
    };
    auto read_i32 = [&](uint32_t r) -> uint32_t {
        return (r == 255) ? mod.const_i32(0) : emit_op(OpBitcast, mod.t_i32, {read_u32(r)});
    };
    auto read_f32 = [&](uint32_t r) -> uint32_t {
        return (r == 255) ? mod.const_f32(0.0f) : emit_op(OpBitcast, mod.t_f32, {read_u32(r)});
    };
    auto write_u32 = [&](uint32_t r, uint32_t val) {
        if (r != 255) emit_op(OpStore, 0, {get_gpr_var(r), val});
    };
    auto write_f32 = [&](uint32_t r, uint32_t val) {
        if (r != 255) write_u32(r, emit_op(OpBitcast, mod.t_u32, {val}));
    };
    auto read_pred = [&](uint32_t p_idx) -> uint32_t {
        bool neg = (p_idx & 8u) != 0;
        uint32_t idx = p_idx & 7u;
        if (idx == 7) return neg ? mod.c_false : mod.c_true;
        uint32_t v = emit_op(OpLoad, mod.t_bool, {get_pred_var(idx)});
        return neg ? emit_op(OpLogicalNot, mod.t_bool, {v}) : v;
    };
    auto write_pred = [&](uint32_t p_idx, uint32_t bval) {
        if ((p_idx & 7u) < 7) emit_op(OpStore, 0, {get_pred_var(p_idx & 7u), bval});
    };
    auto read_cbuf_f32 = [&](uint32_t bank, uint32_t woff) -> uint32_t {
        if (bank == 0) return mod.const_f32(0.0f);
        if (bank == 1) return mod.const_f32_bits(woff < const_words.size() ? const_words[woff] : 0u);
        if (bank == 2) return mod.const_f32_bits(woff);
        uint32_t uv = mod.get_ubo_var(bank);
        uint32_t p = emit_op(OpAccessChain, mod.ptr_type(2, mod.t_f32),
                             {uv, mod.const_i32(0), mod.const_i32((int32_t)((woff >> 2) & 1023u)), mod.const_i32((int32_t)(woff & 3))});
        return emit_op(OpLoad, mod.t_f32, {p});
    };
    auto read_cbuf_dyn_f32 = [&](uint32_t bank, uint32_t r_idx, int32_t boff) -> uint32_t {
        if (bank == 0) return mod.const_f32(0.0f);
        if (bank == 1 && r_idx == 255u) {
            uint32_t wi = (boff >= 0) ? ((uint32_t)boff >> 2) : 0xffffffffu;
            return mod.const_f32_bits(wi < const_words.size() ? const_words[wi] : 0u);
        }
        uint32_t uv = mod.get_ubo_var(bank);
        uint32_t br = read_i32(r_idx);
        if (boff != 0) br = emit_op(OpIAdd, mod.t_i32, {br, mod.const_i32(boff)});
        uint32_t w_idx = emit_op(OpShiftRightLogical, mod.t_i32, {br, mod.const_i32(2)});
        uint32_t c_vec = emit_op(OpBitwiseAnd, mod.t_i32, {emit_op(OpShiftRightLogical, mod.t_i32, {w_idx, mod.const_i32(2)}), mod.const_i32(1023)});
        uint32_t c_cmp = emit_op(OpBitwiseAnd, mod.t_i32, {w_idx, mod.const_i32(3)});
        uint32_t p = emit_op(OpAccessChain, mod.ptr_type(2, mod.t_f32), {uv, mod.const_i32(0), c_vec, c_cmp});
        return emit_op(OpLoad, mod.t_f32, {p});
    };
    auto apply_fmod = [&](uint32_t v, bool is_abs, bool is_neg) -> uint32_t {
        if (is_abs) v = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_FAbs, v});
        if (is_neg) v = emit_op(OpFNegate, mod.t_f32, {v});
        return v;
    };
    auto apply_sat = [&](uint32_t v, bool is_sat) -> uint32_t {
        if (is_sat) v = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_FClamp, v, mod.const_f32(0.0f), mod.const_f32(1.0f)});
        return v;
    };

    std::unordered_map<uint32_t, uint32_t> reg_tex_slot;
    std::unordered_map<uint32_t, int> off_to_idx;
    for (int i = 0; i < (int)insns.size(); i++) off_to_idx[insns[i].off] = i;

    std::vector<uint32_t> block_starts;
    if (!insns.empty()) block_starts.push_back(insns[0].off);
    struct BrInfo { uint32_t pred; uint32_t tgt; };
    std::unordered_map<uint32_t, BrInfo> real_branches;
    std::unordered_set<uint32_t> exit_branches;

    for (int i = 0; i < (int)insns.size(); i++) {
        uint32_t off = insns[i].off, hi = insns[i].hi, lo = insns[i].lo;
        uint32_t hi12 = hi >> 20;
        if (hi12 == 0xe24) {
            int32_t s24 = (int32_t)(((hi & 0xfffu) << 12) | (lo >> 20));
            if (s24 & 0x800000) s24 |= 0xff000000;
            uint32_t tgt = (uint32_t)((int32_t)off + 8 + s24);
            if ((tgt & 31u) == 0u) tgt += 8u;
            uint32_t pred = (lo >> 16) & 0xfu;
            auto tit = off_to_idx.find(tgt);
            bool is_exit_tgt = (tit != off_to_idx.end() && (insns[tit->second].hi >> 20) == 0xe30 && (insns[tit->second].lo & 0x1fu) == 0x0fu);
            if (is_exit_tgt) {
                exit_branches.insert(off);
            } else if (tgt != off && tit != off_to_idx.end()) {
                real_branches[off] = {pred, tgt};
                block_starts.push_back(tgt);
                if (i + 1 < (int)insns.size()) block_starts.push_back(insns[i + 1].off);
            }
        } else if (hi12 == 0xe30 && (lo & 0x1fu) == 0x0fu) {
            if (i + 1 < (int)insns.size()) block_starts.push_back(insns[i + 1].off);
        }
    }
    std::sort(block_starts.begin(), block_starts.end());
    block_starts.erase(std::unique(block_starts.begin(), block_starts.end()), block_starts.end());

    int n_blks = (int)block_starts.size();
    std::unordered_map<uint32_t, int> start_to_bi;
    for (int i = 0; i < n_blks; i++) start_to_bi[block_starts[i]] = i;

    std::vector<std::vector<int>> succs(n_blks);
    for (int bi = 0; bi < n_blks; bi++) {
        uint32_t st_off = block_starts[bi];
        uint32_t end_off = (bi + 1 < n_blks) ? block_starts[bi + 1] : 0x7fffffffu;
        bool ended = false;
        for (const auto& ins : insns) {
            if (ins.off < st_off || ins.off >= end_off) continue;
            auto bit = real_branches.find(ins.off);
            if (bit != real_branches.end()) {
                int t_bi = start_to_bi[bit->second.tgt];
                if ((bit->second.pred & 7u) == 7u) succs[bi].push_back(t_bi);
                else {
                    if (bi + 1 < n_blks) succs[bi].push_back(bi + 1);
                    succs[bi].push_back(t_bi);
                }
                ended = true;
                break;
            }
            if ((ins.hi >> 20) == 0xe30 && (ins.lo & 0x1fu) == 0x0fu) { ended = true; break; }
        }
        if (!ended && bi + 1 < n_blks) succs[bi].push_back(bi + 1);
    }

    std::vector<bool> reach_flag(n_blks, false);
    if (n_blks > 0) {
        std::vector<int> st = {0};
        while (!st.empty()) {
            int u = st.back(); st.pop_back();
            if (reach_flag[u]) continue;
            reach_flag[u] = true;
            for (int v : succs[u]) st.push_back(v);
        }
    }
    std::vector<int> reach_list;
    for (int i = 0; i < n_blks; i++) if (reach_flag[i]) reach_list.push_back(i);

    std::vector<std::unordered_set<int>> pdom(n_blks + 1);
    std::unordered_set<int> all_nodes;
    for (int u : reach_list) all_nodes.insert(u);
    all_nodes.insert(n_blks);
    for (int u : reach_list) pdom[u] = all_nodes;
    pdom[n_blks] = {n_blks};

    bool changed = true;
    while (changed) {
        changed = false;
        for (int ri = (int)reach_list.size() - 1; ri >= 0; ri--) {
            int u = reach_list[ri];
            std::unordered_set<int> ns;
            if (succs[u].empty()) {
                ns.insert(u); ns.insert(n_blks);
            } else {
                bool first_s = true;
                for (int v : succs[u]) {
                    if (first_s) { ns = pdom[v]; first_s = false; }
                    else {
                        for (auto it = ns.begin(); it != ns.end(); ) {
                            if (!pdom[v].count(*it)) it = ns.erase(it);
                            else ++it;
                        }
                    }
                }
                ns.insert(u);
            }
            if (ns != pdom[u]) { pdom[u] = std::move(ns); changed = true; }
        }
    }

    std::vector<uint32_t> blk_lbl(n_blks, 0);
    for (int u : reach_list) blk_lbl[u] = mod.alloc();

    uint32_t entry_lbl = mod.alloc();
    SpvMod::emit(mod.body, OpLabel, {entry_lbl});
    if (!reach_list.empty()) emit_op(OpBranch, 0, {blk_lbl[reach_list[0]]});
    else emit_op(OpReturn, 0, {});

    auto emit_insn_body = [&](uint32_t off, uint32_t hi, uint32_t lo) {
        uint32_t hi12 = hi >> 20, hi16 = hi >> 16;
        uint32_t rd = lo & 0xffu, ra = (lo >> 8) & 0xffu, rb = (lo >> 20) & 0xffu, rc = (hi >> 7) & 0xffu;

        if (hi16 == 0x50b0u || hi12 == 0xe29u || hi12 == 0xf0fu || hi12 == 0x50eu || hi12 == 0xe24u) return;
        if (hi12 == 0xe30u) return;
        if (hi12 == 0xe33u) { return; }
        if (hi12 == 0xf0cu) { write_f32(rd, mod.const_f32(1.0f)); return; }
        if (hi12 == 0x010u) { write_u32(rd, mod.const_u32(((hi & 0xfffffu) << 12) | (lo >> 20))); return; }
        if (hi12 == 0x088u) {
            uint32_t imm = ((hi & 0xfffffu) << 12) | (lo >> 20);
            write_f32(rd, emit_op(OpFAdd, mod.t_f32, {read_f32(ra), mod.const_f32_bits(imm)}));
            return;
        }
        if (hi12 == 0x1e2u || hi12 == 0x1eau) {
            uint32_t imm = ((hi & 0xfffffu) << 12) | (lo >> 20);
            write_f32(rd, emit_op(OpFMul, mod.t_f32, {read_f32(ra), mod.const_f32_bits(imm)}));
            return;
        }
        if (hi12 == 0xefdu) {
            uint32_t aoff = (lo >> 20) & 0x3ffu;
            if (aoff == 0x2f8u) { write_u32(rd, emit_op(OpBitcast, mod.t_u32, {emit_op(OpLoad, mod.t_i32, {get_vtx_id()})})); return; }
            if (aoff == 0x2fcu) { write_u32(rd, emit_op(OpBitcast, mod.t_u32, {emit_op(OpLoad, mod.t_i32, {get_inst_id()})})); return; }
            if (aoff >= 0x80u) {
                int loc = (int)((aoff - 0x80u) >> 4), comp = (int)((aoff >> 2) & 3u);
                bool is_int = int_locs.count(loc) != 0;
                uint32_t v = emit_op(OpLoad, is_int ? mod.t_v4i : mod.t_v4f, {get_in_attr(loc, is_int)});
                uint32_t c = emit_op(OpCompositeExtract, is_int ? mod.t_i32 : mod.t_f32, {v, (uint32_t)comp});
                if (is_int) write_u32(rd, emit_op(OpBitcast, mod.t_u32, {c}));
                else write_f32(rd, c);
            }
            return;
        }
        if (hi12 == 0xeffu) {
            uint32_t aoff = (lo >> 20) & 0x3ffu;
            uint32_t val = read_f32(rd);
            if (aoff >= 0x070u && aoff < 0x080u) {
                uint32_t p = emit_op(OpAccessChain, mod.ptr_type(3, mod.t_f32), {out_pos, mod.const_i32((int32_t)((aoff >> 2) & 3u))});
                emit_op(OpStore, 0, {p, val});
            } else if (aoff >= 0x080u) {
                int loc = (int)((aoff - 0x080u) >> 4);
                uint32_t p = emit_op(OpAccessChain, mod.ptr_type(3, mod.t_f32), {get_out_attr(loc), mod.const_i32((int32_t)((aoff >> 2) & 3u))});
                emit_op(OpStore, 0, {p, val});
            }
            return;
        }
        if (hi12 == 0xef9u) {
            uint32_t bank = (hi >> 4) & 0x1fu;
            int32_t boff = (int32_t)(((hi & 0xfu) << 12) | (lo >> 20));
            if (boff & 0x8000) boff -= 0x10000;
            uint32_t sz_mode = (hi >> 16) & 0x7u;
            uint32_t n_regs = (sz_mode == 6u) ? 4u : ((sz_mode == 5u) ? 2u : 1u);
            for (uint32_t r = 0; r < n_regs && rd + r < 255u; r++) {
                write_f32(rd + r, read_cbuf_dyn_f32(bank, ra, boff + (int32_t)(r * 4u)));
            }
            return;
        }
        if (hi12 == 0xe00u || hi12 == 0xe04u || hi12 == 0xe08u) {
            uint32_t aoff = ((hi & 0x3fu) << 4) | (lo >> 28);
            if (aoff >= 0x070u && aoff < 0x080u) {
                uint32_t fc = emit_op(OpLoad, mod.t_v4f, {get_fragcoord()});
                write_f32(rd, emit_op(OpCompositeExtract, mod.t_f32, {fc, (aoff >> 2) & 3u}));
            } else if (aoff == 0x3fcu) {
                uint32_t ff = emit_op(OpLoad, mod.t_bool, {get_frontfacing()});
                write_u32(rd, emit_op(OpSelect, mod.t_u32, {ff, mod.const_u32(0xffffffffu), mod.const_u32(0u)}));
            } else if (aoff >= 0x080u && aoff < 0x200u) {
                int loc = (int)((aoff - 0x080u) >> 4), comp = (int)((aoff >> 2) & 3u);
                uint32_t v = emit_op(OpLoad, mod.t_v4f, {get_in_attr(loc, false)});
                write_f32(rd, emit_op(OpCompositeExtract, mod.t_f32, {v, (uint32_t)comp}));
            } else {
                write_f32(rd, mod.const_f32(0.0f));
            }
            return;
        }
        if (hi12 == 0xdebu || hi12 == 0xdeau) {
            uint32_t slot = 0;
            if (reg_tex_slot.count(rb)) slot = reg_tex_slot[rb];
            else if (reg_tex_slot.count(ra)) slot = reg_tex_slot[ra];
            uint32_t ttype = (lo >> 28) & 7u;
            uint32_t u = read_f32(ra), v = (ra + 1 < 255u) ? read_f32(ra + 1) : mod.const_f32(0.0f);
            uint32_t rgba;
            if (ttype == 4u) {
                uint32_t w_c = (ra + 2 < 255u) ? read_f32(ra + 2) : mod.const_f32(0.0f);
                uint32_t simg = emit_op(OpLoad, mod.t_simg3d, {mod.get_tex3d_var(slot)});
                uint32_t uvw = emit_op(OpCompositeConstruct, mod.t_v3f, {u, v, w_c});
                rgba = emit_op(OpImageSampleImplicitLod, mod.t_v4f, {simg, uvw});
            } else {
                uint32_t simg = emit_op(OpLoad, mod.t_simg2d, {mod.get_tex_var(slot)});
                uint32_t uv = emit_op(OpCompositeConstruct, mod.t_v2f, {u, v});
                rgba = emit_op(OpImageSampleImplicitLod, mod.t_v4f, {simg, uv});
            }
            uint32_t mask = ((hi & 0x7u) << 1) | (lo >> 31);
            if (mask == 0u) mask = 0x1u;
            uint32_t dr = rd;
            for (uint32_t c = 0; c < 4; c++) {
                if (mask & (1u << c)) write_f32(dr++, emit_op(OpCompositeExtract, mod.t_f32, {rgba, c}));
            }
            return;
        }
        if (hi12 == 0xeb2u) {
            for (uint32_t c = 0; c < 4; c++) if (rd + c < 255u) write_f32(rd + c, mod.const_f32(0.0f));
            return;
        }
        if (hi12 == 0x508u) {
            uint32_t sub = (lo >> 20) & 0x3fu;
            uint32_t a = apply_fmod(read_f32(ra), ((hi >> 14) & 1) != 0, ((hi >> 13) & 1) != 0);
            uint32_t r = a;
            if (sub == 4) {
                uint32_t abs_a = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_FAbs, a});
                uint32_t tiny = emit_op(OpFOrdLessThan, mod.t_bool, {abs_a, mod.const_f32(1e-20f)});
                uint32_t is_neg = emit_op(OpFOrdLessThan, mod.t_bool, {a, mod.const_f32(0.0f)});
                uint32_t safe_tiny = emit_op(OpSelect, mod.t_f32, {is_neg, mod.const_f32(-1e-20f), mod.const_f32(1e-20f)});
                uint32_t safe_a = emit_op(OpSelect, mod.t_f32, {tiny, safe_tiny, a});
                r = emit_op(OpFDiv, mod.t_f32, {mod.const_f32(1.0f), safe_a});
            } else if (sub == 5) {
                uint32_t sa = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_FMax, a, mod.const_f32(1e-20f)});
                r = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_InverseSqrt, sa});
            } else if (sub == 8) {
                uint32_t sa = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_FMax, a, mod.const_f32(0.0f)});
                r = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_Sqrt, sa});
            } else if (sub == 2) {
                uint32_t sa = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_FClamp, a, mod.const_f32(-64.0f), mod.const_f32(64.0f)});
                r = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_Exp2, sa});
            } else if (sub == 3) {
                uint32_t sa = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_FMax, a, mod.const_f32(1e-20f)});
                r = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_Log2, sa});
            }
            else if (sub == 1) r = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_Sin, a});
            else if (sub == 0) r = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_Cos, a});
            write_f32(rd, apply_sat(r, ((hi >> 18) & 1) != 0));
            return;
        }
        if (hi12 == 0x5c9u) {
            write_f32(rd, apply_sat(apply_fmod(read_f32(rb), ((hi >> 14) & 1) != 0, ((hi >> 13) & 1) != 0), ((hi >> 18) & 1) != 0));
            if (reg_tex_slot.count(rb)) reg_tex_slot[rd] = reg_tex_slot[rb];
            return;
        }
        if (hi12 == 0x4c9u) {
            uint32_t bank = (hi >> 2) & 0x1fu, woff = ((hi & 0x3u) << 12) | (lo >> 20);
            if (bank == 2) {
                uint32_t boff = woff * 4u;
                reg_tex_slot[rd] = (boff >= 0x168u && boff <= 0x1e8u) ? ((boff - 0x168u) >> 3) : 0u;
                write_u32(rd, mod.const_u32(boff));
                return;
            }
            write_f32(rd, apply_sat(apply_fmod(read_cbuf_f32(bank, woff), ((hi >> 14) & 1) != 0, ((hi >> 13) & 1) != 0), ((hi >> 18) & 1) != 0));
            return;
        }
        if (hi12 == 0x5c5u || hi12 == 0x4c5u || hi12 == 0x385u || hi12 == 0x395u) {
            uint32_t a, b;
            if (hi12 == 0x5c5u || hi12 == 0x4c5u) {
                a = apply_fmod(read_f32(ra), ((hi >> 14) & 1) != 0, ((hi >> 16) & 1) != 0);
                uint32_t bv = (hi12 == 0x5c5u) ? read_f32(rb) : read_cbuf_f32((hi >> 2) & 0x1fu, ((hi & 0x3u) << 12) | (lo >> 20));
                b = apply_fmod(bv, ((hi >> 17) & 1) != 0, ((hi >> 13) & 1) != 0);
            } else {
                a = apply_fmod(read_f32(ra), ((hi >> 14) & 1) != 0, ((hi >> 16) & 1) != 0);
                b = mod.const_f32_bits((((hi >> 24) & 1u) << 31) | ((hi & 0x7fu) << 24) | ((lo >> 20) << 12));
            }
            write_f32(rd, apply_sat(emit_op(OpFAdd, mod.t_f32, {a, b}), ((hi >> 18) & 1) != 0));
            return;
        }
        if (hi12 == 0x5c6u || hi12 == 0x4c6u || hi12 == 0x386u || hi12 == 0x396u) {
            if (((hi >> 19) & 1u) == 0u) {
                // FMNMX: bit 51 == 0 (PT -> FMin, !PT -> FMax)
                uint32_t a = apply_fmod(read_f32(ra), ((hi >> 14) & 1) != 0, ((hi >> 16) & 1) != 0);
                uint32_t b;
                if (hi12 == 0x5c6u) b = apply_fmod(read_f32(rb), ((hi >> 17) & 1) != 0, ((hi >> 13) & 1) != 0);
                else if (hi12 == 0x4c6u) b = apply_fmod(read_cbuf_f32((hi >> 2) & 0x1fu, ((hi & 0x3u) << 12) | (lo >> 20)), ((hi >> 17) & 1) != 0, ((hi >> 13) & 1) != 0);
                else b = mod.const_f32_bits((((hi >> 24) & 1u) << 31) | ((hi & 0x7fu) << 24) | ((lo >> 20) << 12));
                uint32_t pred5 = (hi >> 7) & 0x1fu;
                uint32_t r;
                if ((pred5 & 7u) == 7u) {
                    r = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, (pred5 == 15u) ? GLSL_FMax : GLSL_FMin, a, b});
                } else {
                    uint32_t cond = read_pred(pred5 & 0xfu);
                    uint32_t mn = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_FMin, a, b});
                    uint32_t mx = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, GLSL_FMax, a, b});
                    r = emit_op(OpSelect, mod.t_f32, {cond, mn, mx});
                }
                write_f32(rd, apply_sat(r, ((hi >> 18) & 1) != 0));
                return;
            }
            uint32_t a = apply_fmod(read_f32(ra), ((hi >> 14) & 1) != 0, ((hi >> 13) & 1) != 0);
            uint32_t b;
            if (hi12 == 0x5c6u) b = apply_fmod(read_f32(rb), ((hi >> 17) & 1) != 0, ((hi >> 16) & 1) != 0);
            else if (hi12 == 0x4c6u) b = apply_fmod(read_cbuf_f32((hi >> 2) & 0x1fu, ((hi & 0x3u) << 12) | (lo >> 20)), ((hi >> 17) & 1) != 0, ((hi >> 16) & 1) != 0);
            else b = mod.const_f32_bits((((hi >> 24) & 1u) << 31) | ((hi & 0x7fu) << 24) | ((lo >> 20) << 12));
            write_f32(rd, apply_sat(emit_op(OpFMul, mod.t_f32, {a, b}), ((hi >> 18) & 1) != 0));
            return;
        }
        if (hi12 == 0x5c4u || hi12 == 0x4c4u || hi12 == 0x384u) {
            if (hi16 == 0x3848u) {
                uint32_t imm20 = ((hi & 0xffu) << 12) | (lo >> 20);
                write_u32(rd, emit_op(OpShiftLeftLogical, mod.t_u32, {read_u32(ra), mod.const_u32(imm20 & 0x1fu)}));
                return;
            }
            if (hi12 == 0x4c4u) {
                uint32_t bank = (hi >> 2) & 0x1fu, woff = ((hi & 0x3u) << 12) | (lo >> 20);
                if (bank == 2u) {
                    uint32_t boff = woff * 4u;
                    if (reg_tex_slot.count(ra)) reg_tex_slot[rd] = reg_tex_slot[ra];
                    else if (boff >= 0x168u && boff <= 0x1e0u) reg_tex_slot[rd] = (boff - 0x168u) >> 3;
                    write_u32(rd, read_u32(ra));
                    return;
                }
            }
            uint32_t a = read_u32(ra);
            uint32_t b;
            if (hi12 == 0x5c4u) b = read_u32(rb);
            else if (hi12 == 0x4c4u) b = emit_op(OpBitcast, mod.t_u32, {read_cbuf_f32((hi >> 2) & 0x1fu, ((hi & 0x3u) << 12) | (lo >> 20))});
            else b = mod.const_u32(((hi & 0xffu) << 12) | (lo >> 20));
            if ((hi >> 7) & 1u) a = emit_op(OpBitwiseXor, mod.t_u32, {a, mod.const_u32(0xffffffffu)});
            if ((hi >> 8) & 1u) b = emit_op(OpBitwiseXor, mod.t_u32, {b, mod.const_u32(0xffffffffu)});
            uint32_t lop = (hi >> 9) & 3u;
            uint32_t r = (lop == 0u) ? emit_op(OpBitwiseAnd, mod.t_u32, {a, b})
                       : ((lop == 1u) ? emit_op(OpBitwiseOr, mod.t_u32, {a, b})
                       : ((lop == 2u) ? emit_op(OpBitwiseXor, mod.t_u32, {a, b}) : b));
            write_u32(rd, r);
            if (hi12 == 0x5c4u) {
                if (reg_tex_slot.count(ra)) reg_tex_slot[rd] = reg_tex_slot[ra];
                else if (reg_tex_slot.count(rb)) reg_tex_slot[rd] = reg_tex_slot[rb];
            }
            return;
        }
        if (hi12 == 0x59au || hi12 == 0x49au || hi12 == 0x51au || hi12 == 0x32au || hi12 == 0x33au) {
            uint32_t a = read_f32(ra), b, c;
            bool neg_ab = ((hi >> 16) & 1) != 0, neg_c = ((hi >> 17) & 1) != 0;
            if (hi12 == 0x59au) { b = read_f32(rb); c = read_f32(rc); }
            else if (hi12 == 0x49au) { b = read_cbuf_f32((hi >> 2) & 0x1fu, ((hi & 0x3u) << 12) | (lo >> 20)); c = read_f32(rc); }
            else if (hi12 == 0x51au) { b = read_f32(rc); c = read_cbuf_f32((hi >> 2) & 0x1fu, ((hi & 0x3u) << 12) | (lo >> 20)); }
            else {
                uint32_t iv = mod.const_f32_bits((((hi >> 24) & 1u) << 31) | ((hi & 0x7fu) << 24) | ((lo >> 20) << 12));
                b = iv; c = read_f32(rc);
            }
            uint32_t ab = emit_op(OpFMul, mod.t_f32, {a, b});
            if (neg_ab) ab = emit_op(OpFNegate, mod.t_f32, {ab});
            if (neg_c) c = emit_op(OpFNegate, mod.t_f32, {c});
            write_f32(rd, apply_sat(emit_op(OpFAdd, mod.t_f32, {ab, c}), ((hi >> 18) & 1) != 0));
            return;
        }
        if (hi12 == 0x5cau && ((hi >> 19) & 1u) != 0) {
            uint32_t rm = (hi >> 7) & 3u;
            uint32_t gop = (rm == 1u) ? GLSL_Floor : ((rm == 2u) ? GLSL_Ceil : ((rm == 3u) ? GLSL_Trunc : GLSL_RoundEven));
            uint32_t v = apply_fmod(read_f32(rb), ((hi >> 14) & 1) != 0, ((hi >> 13) & 1) != 0);
            write_f32(rd, apply_sat(emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, gop, v}), ((hi >> 18) & 1) != 0));
            return;
        }
        if (hi12 == 0x5cau || hi12 == 0x4cau) {
            uint32_t cond = read_pred((hi >> 7) & 0xfu), a = read_f32(ra);
            uint32_t b = (hi12 == 0x5cau) ? read_f32(rb) : read_cbuf_f32((hi >> 2) & 0x1fu, ((hi & 0x3u) << 12) | (lo >> 20));
            write_f32(rd, emit_op(OpSelect, mod.t_f32, {cond, a, b}));
            return;
        }
        if (hi12 == 0x5c1u) { write_u32(rd, emit_op(OpBitcast, mod.t_u32, {emit_op(OpIAdd, mod.t_i32, {read_i32(ra), read_i32(rb)})})); return; }
        if (hi12 == 0x360u || hi12 == 0x362u) {
            uint32_t imm16 = ((hi & 0xfu) << 12) | (lo >> 20);
            uint32_t va = read_u32(ra);
            uint32_t a16 = ((hi >> 4) & 1u)
                ? emit_op(OpShiftRightLogical, mod.t_u32, {va, mod.const_u32(16)})
                : emit_op(OpBitwiseAnd, mod.t_u32, {va, mod.const_u32(0xffffu)});
            uint32_t prod = emit_op(OpIMul, mod.t_u32, {a16, mod.const_u32(imm16)});
            if (hi12 == 0x362u) prod = emit_op(OpShiftLeftLogical, mod.t_u32, {prod, mod.const_u32(16)});
            write_u32(rd, emit_op(OpIAdd, mod.t_u32, {prod, read_u32(rc)}));
            return;
        }
        if (hi12 == 0x5cbu) {
            bool is_signed = ((lo >> 13) & 1u) != 0;
            uint32_t fv = is_signed ? emit_op(OpConvertSToF, mod.t_f32, {read_i32(rb)}) : emit_op(OpConvertUToF, mod.t_f32, {read_u32(rb)});
            write_f32(rd, fv);
            return;
        }
        if (hi12 == 0x5ccu || hi12 == 0x5c8u) { write_u32(rd, emit_op(OpBitcast, mod.t_u32, {emit_op(OpConvertFToS, mod.t_i32, {read_f32(rb)})})); return; }
        if (hi12 == 0x5ceu) { write_f32(rd, read_f32(rb)); return; }

        if (hi12 == 0x58au || hi12 == 0x58bu || hi12 == 0x488u) {
            uint32_t a = read_f32(ra);
            uint32_t b = (hi12 == 0x488u) ? read_cbuf_f32((hi >> 2) & 0x1fu, ((hi & 0x3u) << 12) | (lo >> 20)) : read_f32(rb);
            uint32_t r = emit_op(OpExtInst, mod.t_f32, {mod.id_glsl, (hi12 == 0x58au) ? GLSL_FMin : GLSL_FMax, a, b});
            write_f32(rd, apply_sat(r, ((hi >> 18) & 1) != 0));
            return;
        }
        // FSETP / ISETP / FSET / ISET
        bool is_int_cmp = (hi12 == 0x5b6u || hi12 == 0x4b6u || hi12 == 0x5b5u || hi12 == 0x374u || hi12 == 0x4b4u);
        bool is_flt_cmp = (hi12 == 0x5bbu || hi12 == 0x4bbu || hi12 == 0x36bu || hi12 == 0x37bu || hi12 == 0x5bau || hi12 == 0x4bau);
        if (!is_int_cmp && !is_flt_cmp) return;
        bool is_pred_dst = (hi12 == 0x5bbu || hi12 == 0x4bbu || hi12 == 0x36bu || hi12 == 0x37bu || hi12 == 0x5b6u || hi12 == 0x4b6u || hi12 == 0x374u);
        uint32_t cc4 = (hi >> 16) & 0xfu;
        uint32_t cc = cc4 & 7u;
        uint32_t cres = 0;
        if (is_int_cmp) {
            bool int_signed = (cc4 & 1u) != 0;
            uint32_t int_cc = (cc4 >> 1) & 7u;
            uint32_t a = int_signed ? read_i32(ra) : read_u32(ra), b;
            uint32_t bt = int_signed ? mod.t_i32 : mod.t_u32;
            if (hi12 == 0x4b6u || hi12 == 0x4b4u) b = emit_op(OpBitcast, bt, {read_cbuf_f32((hi >> 2) & 0x1fu, ((hi & 0x3u) << 12) | (lo >> 20))});
            else if (hi12 == 0x374u) {
                uint32_t uiv = ((hi & 0xffu) << 12) | (lo >> 20);
                if (int_signed) {
                    int32_t iv = (int32_t)uiv;
                    if (iv & 0x80000) iv |= 0xfff00000;
                    b = mod.const_i32(iv);
                } else {
                    b = mod.const_u32(uiv);
                }
            } else b = int_signed ? read_i32(rb) : read_u32(rb);
            if (int_cc == 0u) cres = mod.c_false;
            else if (int_cc == 7u) cres = mod.c_true;
            else {
                static const uint16_t simap[8] = {OpINotEqual, OpSLessThan, OpIEqual, OpSLessThanEqual, OpSGreaterThan, OpINotEqual, OpSGreaterThanEqual, OpINotEqual};
                static const uint16_t uimap[8] = {OpINotEqual, (uint16_t)176, OpIEqual, (uint16_t)178, (uint16_t)172, OpINotEqual, (uint16_t)174, OpINotEqual};
                cres = emit_op(int_signed ? simap[int_cc] : uimap[int_cc], mod.t_bool, {a, b});
            }
        } else {
            uint32_t a = read_f32(ra), b;
            if (hi12 == 0x4bbu || hi12 == 0x4bau) b = read_cbuf_f32((hi >> 2) & 0x1fu, ((hi & 0x3u) << 12) | (lo >> 20));
            else if (hi12 == 0x36bu || hi12 == 0x37bu) b = mod.const_f32_bits((((hi >> 24) & 1u) << 31) | ((hi & 0x7fu) << 24) | ((lo >> 20) << 12));
            else b = read_f32(rb);
            if (cc4 == 0u) cres = mod.c_false;
            else if (cc4 == 15u) cres = mod.c_true;
            else if (cc4 == 8u) cres = emit_op((uint16_t)183 /*OpFUnordNotEqual*/, mod.t_bool, {a, a});
            else if (cc4 == 7u) cres = emit_op((uint16_t)180 /*OpFOrdEqual*/, mod.t_bool, {a, a});
            else {
                static const uint16_t fmap_ord[8]   = {184, 184, 180, 188, 186, 182, 190, 184};
                static const uint16_t fmap_unord[8] = {185, 185, 181, 189, 187, 183, 191, 185};
                cres = emit_op((cc4 & 8u) ? fmap_unord[cc] : fmap_ord[cc], mod.t_bool, {a, b});
            }
        }
        if (is_pred_dst) {
            uint32_t pp = (hi >> 7) & 0xfu, bop = (hi >> 13) & 3u;
            uint32_t pd0 = (lo >> 3) & 7u, pd1 = lo & 7u;
            uint32_t ncres = (pd1 < 7u && pd1 != pd0) ? emit_op(OpLogicalNot, mod.t_bool, {cres}) : 0u;
            if ((pp & 7u) != 7u) {
                uint32_t pv = read_pred(pp);
                uint16_t bop_op = (bop == 1u) ? (uint16_t)166 /*Or*/ : ((bop == 2u) ? (uint16_t)165 /*Xor*/ : (uint16_t)167 /*And*/);
                cres = emit_op(bop_op, mod.t_bool, {cres, pv});
                if (ncres) ncres = emit_op(bop_op, mod.t_bool, {ncres, pv});
            }
            write_pred(pd0, cres);
            if (ncres) write_pred(pd1, ncres);
        } else {
            uint32_t ut = mod.const_u32((hi12 == 0x5bau || hi12 == 0x4bau) ? 0x3f800000u : 0xffffffffu);
            write_u32(rd, emit_op(OpSelect, mod.t_u32, {cres, ut, mod.const_u32(0)}));
        }
    };

    for (int ri = 0; ri < (int)reach_list.size(); ri++) {
        int bi = reach_list[ri];
        uint32_t st_off = block_starts[bi];
        uint32_t end_off = (bi + 1 < n_blks) ? block_starts[bi + 1] : 0x7fffffffu;
        SpvMod::emit(mod.body, OpLabel, {blk_lbl[bi]});
        bool terminated = false;

        for (const auto& ins : insns) {
            if (ins.off < st_off || ins.off >= end_off) continue;
            uint32_t hi = ins.hi, lo = ins.lo, hi12 = hi >> 20, pred = (lo >> 16) & 0xfu;

            auto bit = real_branches.find(ins.off);
            if (bit != real_branches.end()) {
                uint32_t tgt_lbl = blk_lbl[start_to_bi[bit->second.tgt]];
                uint32_t fall_lbl = (bi + 1 < n_blks && reach_flag[bi + 1]) ? blk_lbl[bi + 1] : 0;
                if ((bit->second.pred & 7u) == 7u || fall_lbl == 0) {
                    emit_op(OpBranch, 0, {tgt_lbl});
                } else {
                    uint32_t cond = read_pred(bit->second.pred);
                    int m_bi = -1;
                    for (int cand : pdom[bi]) {
                        if (cand > bi && cand < n_blks && (m_bi < 0 || cand < m_bi)) m_bi = cand;
                    }
                    uint32_t merge_lbl = (m_bi >= 0 && blk_lbl[m_bi] != 0) ? blk_lbl[m_bi] : ((bit->second.tgt > ins.off) ? tgt_lbl : fall_lbl);
                    emit_op(OpSelectionMerge, 0, {merge_lbl, 0});
                    emit_op(OpBranchConditional, 0, {cond, tgt_lbl, fall_lbl});
                }
                terminated = true;
                break;
            }
            auto emit_exit_ret = [&]() {
                if (stage == Stage::Fragment) {
                    uint32_t om = (has_hdr) ? sph[18] : 0xfu;
                    int nrt = 1;
                    for (int rt = 1; rt < 4; rt++) if ((om >> (rt * 4)) & 0xfu) nrt = rt + 1;
                    for (int rt = 0; rt < nrt; rt++) {
                        uint32_t vec = emit_op(OpCompositeConstruct, mod.t_v4f, {
                            read_f32((uint32_t)rt * 4u + 0u), read_f32((uint32_t)rt * 4u + 1u),
                            read_f32((uint32_t)rt * 4u + 2u), read_f32((uint32_t)rt * 4u + 3u)
                        });
                        emit_op(OpStore, 0, {get_out_attr(rt), vec});
                    }
                }
                emit_op(OpReturn, 0, {});
            };
            bool is_exit_insn = (hi12 == 0xe30u && (lo & 0x1fu) == 0x0fu) || (exit_branches.count(ins.off) != 0);
            if (hi12 == 0xe33u) {
                continue;
            }
            if (is_exit_insn && (pred & 7u) == 7u) {
                emit_exit_ret();
                terminated = true;
                break;
            }
            if ((pred & 7u) != 7u) {
                uint32_t cond = read_pred(pred), then_lbl = mod.alloc(), merge_lbl = mod.alloc();
                emit_op(OpSelectionMerge, 0, {merge_lbl, 0});
                emit_op(OpBranchConditional, 0, {cond, then_lbl, merge_lbl});
                SpvMod::emit(mod.body, OpLabel, {then_lbl});
                if (hi12 == 0xe33u) emit_op(OpKill, 0, {});
                else if (is_exit_insn) emit_exit_ret();
                else { emit_insn_body(ins.off, hi, lo); emit_op(OpBranch, 0, {merge_lbl}); }
                SpvMod::emit(mod.body, OpLabel, {merge_lbl});
                continue;
            }
            emit_insn_body(ins.off, hi, lo);
        }
        if (!terminated) {
            if (bi + 1 < n_blks && reach_flag[bi + 1]) emit_op(OpBranch, 0, {blk_lbl[bi + 1]});
            else emit_op(OpReturn, 0, {});
        }
    }

    std::vector<uint32_t> init_words;
    for (const auto& kv : gpr_vars) SpvMod::emit(init_words, OpStore, {kv.second, mod.const_u32(0u)});
    for (const auto& kv : pred_vars) SpvMod::emit(init_words, OpStore, {kv.second, mod.c_false});
    mod.body.insert(mod.body.begin() + 2, init_words.begin(), init_words.end());

    res.spirv = mod.finalize();
    res.used_ubo_mask = mod.used_ubo_mask;
    res.used_tex_mask = mod.used_tex_mask;
    res.ok = !res.spirv.empty();
    return res;
}

} // namespace maxwell_spv
