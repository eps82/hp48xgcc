#ifndef HP48XGCC_BINUTILS_OBJECT_HPP
#define HP48XGCC_BINUTILS_OBJECT_HPP

#include "nib_str.hpp"
#include "str.hpp"

#include <cstdint>
#include <list>
#include <map>

class SourceLine;

constexpr uint32_t CLLD_OBJECT_MAGIC = 0x434C4C44u; // "CLLD"

class Symbol {
public:
    Str name;

    uint64_t ivalue = 0;
    double fvalue = 0.0;
    SourceLine *reference = nullptr;

    bool resolved = false;
    bool numerical = false;
    bool accessed = false;
    bool external = false;
    bool isfloat = false;

    Symbol() = default;
    Symbol(const Symbol &) = default;
    Symbol &operator=(const Symbol &) = default;

    Symbol(const Str &n, double v)
        : name(n), fvalue(v), resolved(true), isfloat(true) {}

    Symbol(const Str &n, uint64_t v)
        : name(n), ivalue(v), resolved(true), isfloat(false) {}

    explicit Symbol(const Str &n)
        : name(n) {}

    int compare(const Symbol &rv) const { return name.compare(rv.name); }
};

class Reloc {
public:
    uint32_t offset = 0;

    Reloc() = default;
    explicit Reloc(uint32_t o) : offset(o) {}
};

class Import {
public:
    uint32_t offset = 0;
    int32_t nibsize = 0;    // In clld shared-lib imports, reused as targetlib number
    Str name;
    bool reloc_demand = false;

    Import() = default;
    Import(uint32_t o, int32_t s, const Str &n, bool rd)
        : offset(o), nibsize(s), name(n), reloc_demand(rd) {}

    int32_t &targetlib() { return nibsize; }
    int32_t targetlib() const { return nibsize; }
};

class ObjectFile {
public:
    Str name;

    std::list<Reloc> relocs;
    std::list<Import> imports;
    std::map<Str, Symbol> exports;

    NibStr body;

    bool shared = false;
    bool used = false;
    bool fail = false;

    ObjectFile() = default;
    virtual ~ObjectFile() = default;
};

hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const Symbol &sym);
hp48::BinaryReader &operator>>(hp48::BinaryReader &in, Symbol &sym);

hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const Reloc &r);
hp48::BinaryReader &operator>>(hp48::BinaryReader &in, Reloc &r);

hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const Import &i);
hp48::BinaryReader &operator>>(hp48::BinaryReader &in, Import &i);

hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const ObjectFile &of);
hp48::BinaryReader &operator>>(hp48::BinaryReader &in, ObjectFile &of);

#endif // HP48XGCC_BINUTILS_OBJECT_HPP
