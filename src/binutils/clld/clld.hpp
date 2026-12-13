#ifndef HP48XGCC_BINUTILS_CLLD_HPP
#define HP48XGCC_BINUTILS_CLLD_HPP

#include "object.hpp"

#include <cstdint>
#include <list>

class InternalReloc {
public:
    ObjectFile *obj = nullptr;
    uint32_t offset = 0;       // Used when !obj->shared
    Import *shimport = nullptr; // Used when obj->shared

    InternalReloc() = default;
    InternalReloc(ObjectFile *o, uint32_t s) : obj(o), offset(s), shimport(nullptr) {}
    InternalReloc(ObjectFile *o, Import *i) : obj(o), offset(0), shimport(i) {}
};

class CodeImport : public Import {
public:
    uint32_t liboff = 0;

    CodeImport() = default;
    CodeImport(uint32_t o, int32_t t, const Str &n, uint32_t l)
        : Import(o, t, n, false), liboff(l) {}
};

class InternalObjectFile : public ObjectFile {
public:
    std::list<InternalReloc> intrelocs;
    std::list<Import> shimports;
    int32_t ShLibNumber = 0;

    InternalObjectFile() = default;
};

int resolve_references(std::list<InternalObjectFile> &obs,
                       std::list<CodeImport> &cimports,
                       std::list<InternalObjectFile *> &shlibs);

extern bool verbose;
extern bool shared;

#endif // HP48XGCC_BINUTILS_CLLD_HPP
