#ifndef HP48XGCC_BINUTILS_OBJECT_HPP
#define HP48XGCC_BINUTILS_OBJECT_HPP

#include "nib_str.hpp"
#include "str.hpp"

#include <cstdint>
#include <list>
#include <map>
#include <vector>

class SourceLine;

constexpr uint32_t CLLD_OBJECT_MAGIC   = 0x434C4C44u; // "CLLD"
constexpr uint32_t CLLD_DEBUG_MAGIC    = 0x44424731u; // "DBG1"
constexpr uint32_t CLLD_DEBUG_MAGIC_V2 = 0x44424732u; // "DBG2" (+ STABS)

struct DebugLineEntry {
    uint32_t offset = 0;   // nibble offset within object body
    uint32_t file_idx = 0; // index into ObjectFile::debug_files
    uint32_t line = 0;     // 1-based source line number
};

struct DebugFuncEntry {
    Str name;
    uint32_t start_offset = 0;
    uint32_t end_offset = 0;
    uint32_t frame_size = 0;
    uint32_t file_idx = 0;
    uint32_t start_line = 0;
    bool is_leaf = false;
};

struct DebugStabEntry {
    Str text;
    uint8_t type = 0;
    uint8_t other = 0;
    uint16_t desc = 0;
    int64_t value = 0;
    bool is_addr = false;
};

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

    // Optional debug metadata (only serialized when non-empty; backward compatible)
    std::vector<Str> debug_files;
    std::vector<DebugLineEntry> debug_lines;
    std::vector<DebugFuncEntry> debug_funcs;
    std::vector<DebugStabEntry> debug_stabs;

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
