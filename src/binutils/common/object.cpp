#include "object.hpp"
#include "binary_io.hpp"
#include "compat_error.hpp"

hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const Symbol &sym) {
    out.write_bool(sym.isfloat);
    if (sym.isfloat) {
        out.write_f64(sym.fvalue);
    } else {
        out.write_u64(sym.ivalue);
    }
    out << sym.name;
    out.write_bool(sym.numerical);
    return out;
}

hp48::BinaryReader &operator>>(hp48::BinaryReader &in, Symbol &sym) {
    in.read_bool(sym.isfloat);
    if (sym.isfloat) {
        in.read_f64(sym.fvalue);
        sym.ivalue = 0;
    } else {
        in.read_u64(sym.ivalue);
        sym.fvalue = 0.0;
    }
    in >> sym.name;
    in.read_bool(sym.numerical);

    sym.resolved = true;
    sym.accessed = false;
    sym.external = false;
    sym.reference = nullptr;
    return in;
}

hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const Reloc &r) {
    out.write_u32(r.offset);
    return out;
}

hp48::BinaryReader &operator>>(hp48::BinaryReader &in, Reloc &r) {
    in.read_u32(r.offset);
    return in;
}

hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const Import &i) {
    out.write_u32(i.offset);
    out.write_i32(i.nibsize);
    out << i.name;
    out.write_bool(i.reloc_demand);
    return out;
}

hp48::BinaryReader &operator>>(hp48::BinaryReader &in, Import &i) {
    in.read_u32(i.offset);
    in.read_i32(i.nibsize);
    in >> i.name;
    in.read_bool(i.reloc_demand);
    return in;
}

hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const ObjectFile &of) {
    out.write_u32(CLLD_OBJECT_MAGIC);
    out << of.name;

    out.write_u32(static_cast<uint32_t>(of.relocs.size()));
    for (const auto &r : of.relocs) {
        out << r;
    }

    out.write_u32(static_cast<uint32_t>(of.imports.size()));
    for (const auto &imp : of.imports) {
        out << imp;
    }

    out.write_u32(static_cast<uint32_t>(of.exports.size()));
    for (const auto &kv : of.exports) {
        out << kv.second;
    }

    out.write_bool(of.shared);
    out << of.body;

    // Append optional DBG2 trailer only when debug info is present (preserves
    // bit-for-bit parity for non-debug .o / .slo files).
    if (!of.debug_files.empty() || !of.debug_lines.empty() ||
        !of.debug_funcs.empty() || !of.debug_stabs.empty()) {
        out.write_u32(CLLD_DEBUG_MAGIC_V2);
        out.write_u32(static_cast<uint32_t>(of.debug_files.size()));
        for (const auto &f : of.debug_files) {
            out << f;
        }
        out.write_u32(static_cast<uint32_t>(of.debug_lines.size()));
        for (const auto &dl : of.debug_lines) {
            out.write_u32(dl.offset);
            out.write_u32(dl.file_idx);
            out.write_u32(dl.line);
        }
        out.write_u32(static_cast<uint32_t>(of.debug_funcs.size()));
        for (const auto &df : of.debug_funcs) {
            out << df.name;
            out.write_u32(df.start_offset);
            out.write_u32(df.end_offset);
            out.write_u32(df.frame_size);
            out.write_u32(df.file_idx);
            out.write_u32(df.start_line);
            out.write_bool(df.is_leaf);
        }
        out.write_u32(static_cast<uint32_t>(of.debug_stabs.size()));
        for (const auto &st : of.debug_stabs) {
            out << st.text;
            out.write_u8(st.type);
            out.write_u8(st.other);
            out.write_u32(static_cast<uint32_t>(st.desc));
            out.write_u64(static_cast<uint64_t>(st.value));
            out.write_bool(st.is_addr);
        }
    }
    return out;
}

hp48::BinaryReader &operator>>(hp48::BinaryReader &in, ObjectFile &of) {
    of.fail = true;
    of.relocs.clear();
    of.imports.clear();
    of.exports.clear();
    of.body.clear();
    of.debug_files.clear();
    of.debug_lines.clear();
    of.debug_funcs.clear();
    of.debug_stabs.clear();

    uint32_t magic = 0;
    if (!in.read_u32(magic) || magic != CLLD_OBJECT_MAGIC) {
        set_error("BIstream >> ObjectFile ", "invalid magic number in object file");
        return in;
    }

    in >> of.name;
    if (of.name.fail || in.fail()) {
        add_error("BIstream >> ObjectFile ", "invalid object name in stream");
        return in;
    }

    uint32_t count = 0;
    if (!in.read_u32(count)) {
        set_error("BIstream >> ObjectFile ", "invalid reloc count in stream");
        return in;
    }
    for (uint32_t i = 0; i < count; ++i) {
        Reloc r;
        in >> r;
        if (in.fail()) {
            set_error("BIstream >> ObjectFile ", "invalid reloc entry in stream");
            return in;
        }
        of.relocs.push_back(r);
    }

    if (!in.read_u32(count)) {
        set_error("BIstream >> ObjectFile ", "invalid import count in stream");
        return in;
    }
    for (uint32_t i = 0; i < count; ++i) {
        Import imp;
        in >> imp;
        if (in.fail()) {
            set_error("BIstream >> ObjectFile ", "invalid import entry in stream");
            return in;
        }
        of.imports.push_back(std::move(imp));
    }

    if (!in.read_u32(count)) {
        set_error("BIstream >> ObjectFile ", "invalid export count in stream");
        return in;
    }
    for (uint32_t i = 0; i < count; ++i) {
        Symbol sym;
        in >> sym;
        if (in.fail()) {
            set_error("BIstream >> ObjectFile ", "invalid export symbol in stream");
            return in;
        }
        of.exports[sym.name] = std::move(sym);
    }

    in.read_bool(of.shared);
    in >> of.body;

    of.used = false;
    if (in.fail() || of.body.fail) {
        set_error("BIstream >> ObjectFile ", "invalid body data in stream");
        return in;
    }

    // Read optional DBG1 / DBG2 debug trailer if present
    if (in.has_more()) {
        uint32_t dbg_magic = 0;
        if (in.read_u32(dbg_magic) &&
            (dbg_magic == CLLD_DEBUG_MAGIC || dbg_magic == CLLD_DEBUG_MAGIC_V2)) {
            uint32_t dcount = 0;
            if (!in.read_u32(dcount)) {
                set_error("BIstream >> ObjectFile ", "invalid debug file count");
                return in;
            }
            of.debug_files.reserve(dcount);
            for (uint32_t i = 0; i < dcount; ++i) {
                Str fname;
                in >> fname;
                if (in.fail()) {
                    set_error("BIstream >> ObjectFile ", "invalid debug file entry");
                    return in;
                }
                of.debug_files.push_back(std::move(fname));
            }
            if (!in.read_u32(dcount)) {
                set_error("BIstream >> ObjectFile ", "invalid debug line count");
                return in;
            }
            of.debug_lines.reserve(dcount);
            for (uint32_t i = 0; i < dcount; ++i) {
                DebugLineEntry dl;
                if (!in.read_u32(dl.offset) || !in.read_u32(dl.file_idx) || !in.read_u32(dl.line)) {
                    set_error("BIstream >> ObjectFile ", "invalid debug line entry");
                    return in;
                }
                of.debug_lines.push_back(dl);
            }
            if (!in.read_u32(dcount)) {
                set_error("BIstream >> ObjectFile ", "invalid debug func count");
                return in;
            }
            of.debug_funcs.reserve(dcount);
            for (uint32_t i = 0; i < dcount; ++i) {
                DebugFuncEntry df;
                in >> df.name;
                if (in.fail() ||
                    !in.read_u32(df.start_offset) ||
                    !in.read_u32(df.end_offset) ||
                    !in.read_u32(df.frame_size) ||
                    !in.read_u32(df.file_idx) ||
                    !in.read_u32(df.start_line) ||
                    !in.read_bool(df.is_leaf)) {
                    set_error("BIstream >> ObjectFile ", "invalid debug func entry");
                    return in;
                }
                of.debug_funcs.push_back(std::move(df));
            }
            if (dbg_magic == CLLD_DEBUG_MAGIC_V2) {
                if (!in.read_u32(dcount)) {
                    set_error("BIstream >> ObjectFile ", "invalid debug stab count");
                    return in;
                }
                of.debug_stabs.reserve(dcount);
                for (uint32_t i = 0; i < dcount; ++i) {
                    DebugStabEntry st;
                    uint32_t desc32 = 0;
                    uint64_t val64 = 0;
                    in >> st.text;
                    if (in.fail() ||
                        !in.read_u8(st.type) ||
                        !in.read_u8(st.other) ||
                        !in.read_u32(desc32) ||
                        !in.read_u64(val64) ||
                        !in.read_bool(st.is_addr)) {
                        set_error("BIstream >> ObjectFile ", "invalid debug stab entry");
                        return in;
                    }
                    st.desc = static_cast<uint16_t>(desc32);
                    st.value = static_cast<int64_t>(val64);
                    of.debug_stabs.push_back(std::move(st));
                }
            }
        }
    }

    of.fail = false;
    return in;
}
