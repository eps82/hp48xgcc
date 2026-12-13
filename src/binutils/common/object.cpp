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
    return out;
}

hp48::BinaryReader &operator>>(hp48::BinaryReader &in, ObjectFile &of) {
    of.fail = true;
    of.relocs.clear();
    of.imports.clear();
    of.exports.clear();
    of.body.clear();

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

    of.fail = false;
    return in;
}
