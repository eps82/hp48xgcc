// OBJDUMP - Object file (.o/.slo) and HP48/HP49 binary inspector & Saturn disassembler.
// Based on Eddie C. Dost's objdump.c (1995), modernized to ISO C++17 with fixed-width I/O.

#include "binary_io.hpp"
#include "compat_error.hpp"
#include "disasm.h"
#include "object.hpp"

#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr int CODE_BUF_LEN = 20;
constexpr uint32_t GCCLDD_MAGIC = 0x47430u;

constexpr uint32_t DOCOL  = 0x02d9du;
constexpr uint32_t DOEXT0 = 0x02b88u;
constexpr uint32_t DOIDNT = 0x02e48u;

std::string g_progname;
std::vector<uint8_t> g_code;

uint32_t read_nibbles(uint32_t addr, int len) {
    uint32_t res = 0;
    addr += static_cast<uint32_t>(len);
    while (len-- > 0) {
        res = (res << 4) | read_nibble(--addr);
    }
    return res;
}

std::string hexstr(uint32_t addr, uint32_t len) {
    std::string buf;
    buf.reserve(len > static_cast<uint32_t>(CODE_BUF_LEN) ? len : CODE_BUF_LEN);
    for (uint32_t i = 0; i < len; ++i) {
        unsigned int nib = read_nibble(addr + i);
        buf.push_back(nib < 10u ? static_cast<char>('0' + nib) : static_cast<char>('A' + (nib - 10u)));
    }
    while (buf.size() < static_cast<std::size_t>(CODE_BUF_LEN)) {
        buf.push_back(' ');
    }
    return buf;
}

void dump_code(uint32_t codestart, uint32_t codeend) {
    uint32_t addr = codestart;
    char inst[256];

    while (addr < codeend) {
        uint32_t next = static_cast<uint32_t>(disassemble(addr, inst));
        if (next <= addr) {
            std::fprintf(stdout, "0x%05" PRIX32 ": <disassembler stalled>\n", addr - codestart);
            break;
        }
        std::string hx = hexstr(addr, next - addr);
        std::fprintf(stdout, "0x%05" PRIX32 ": %s %s\n", addr - codestart, hx.c_str(), inst);
        addr = next;
    }
}

int dump_object_file(std::ifstream &in) {
    in.clear();
    in.seekg(0, std::ios::beg);

    hp48::BinaryReader reader(in);
    ObjectFile of;
    reader >> of;
    if (of.fail) {
        disp_error();
        return 1;
    }

    std::fprintf(stdout, "Name: `%s'\n", of.name.c_str());

    std::fprintf(stdout, "Relocs: %zu\n", of.relocs.size());
    std::size_t idx = 0;
    for (const auto &rel : of.relocs) {
        std::fprintf(stdout, "Reloc %zu: at 0x%05" PRIX32 "\n", idx++, rel.offset);
    }

    std::fprintf(stdout, "Imports: %zu\n", of.imports.size());
    idx = 0;
    for (const auto &imp : of.imports) {
        std::fprintf(stdout, "Import %zu: `%s' offset 0x%05" PRIX32 " len 0x%05" PRIX32 " %s\n",
                     idx++, imp.name.c_str(), imp.offset,
                     static_cast<uint32_t>(imp.nibsize),
                     imp.reloc_demand ? "relocate" : "");
    }

    std::fprintf(stdout, "Symbols: %zu\n", of.exports.size());
    idx = 0;
    for (const auto &kv : of.exports) {
        const Symbol &sym = kv.second;
        std::fprintf(stdout, "Symbol %zu: %s `%s'",
                     idx++,
                     sym.numerical ? (sym.isfloat ? "float" : "int") : "function",
                     sym.name.c_str());
        if (!sym.numerical) {
            std::fprintf(stdout, " offset 0x%05" PRIX32 "\n", static_cast<uint32_t>(sym.ivalue));
        } else if (sym.isfloat) {
            std::fprintf(stdout, " value %0.11E\n", sym.fvalue);
        } else {
            std::fprintf(stdout, " value %016" PRIX64 "\n", sym.ivalue);
        }
    }

    std::fprintf(stdout, "Shared: %s\n", of.shared ? "yes" : "no");
    std::fprintf(stdout, "Code len: 0x%05" PRIX32 "\n", of.body.length());

    g_code.assign(of.body.bytes(), of.body.bytes() + of.body.byte_length());
    dump_code(0, of.body.length());
    g_code.clear();
    return 0;
}

struct BinImport {
    uint32_t offset = 0;
    int libnum = 0;
    uint32_t liboff = 0;
};

struct BinShlib {
    std::string name;
    std::vector<BinImport> imports;
};

int dump_hp_binary(std::ifstream &in, const char hpstr[8]) {
    const char *model = (std::strncmp(hpstr, "HPHP49-", 7) == 0) ? "HP49" : "HP48";
    std::fprintf(stdout, "%s binary Rev %c\n", model, hpstr[7]);

    in.seekg(0, std::ios::end);
    std::streamoff total_size = in.tellg();
    if (total_size < 8) {
        std::fprintf(stderr, "%s: truncated binary file\n", g_progname.c_str());
        return 1;
    }

    std::size_t body_size = static_cast<std::size_t>(total_size - 8);
    g_code.resize(body_size);
    in.seekg(8, std::ios::beg);
    if (body_size > 0 && !in.read(reinterpret_cast<char *>(g_code.data()), static_cast<std::streamsize>(body_size))) {
        std::fprintf(stderr, "%s: can't read binary payload\n", g_progname.c_str());
        return 1;
    }

    uint32_t pc = 0;
    if (DOCOL != read_nibbles(pc, 5)) {
        std::fprintf(stdout, "%s: no Composite object\n", g_progname.c_str());
        return 1;
    }
    pc += 5;

    std::vector<BinShlib> libs;
    while (DOIDNT == read_nibbles(pc, 5)) {
        pc += 5;
        uint32_t idlen = read_nibbles(pc, 2);
        pc += 2;
        BinShlib sh;
        sh.name.reserve(idlen);
        for (uint32_t i = 0; i < idlen; ++i) {
            sh.name.push_back(static_cast<char>(read_nibbles(pc, 2)));
            pc += 2;
        }
        // Prepend to match LIFO stack order in original objdump
        libs.insert(libs.begin(), std::move(sh));
    }

    if (DOEXT0 != read_nibbles(pc, 5)) {
        std::fprintf(stdout, "%s: no LibraryData found\n", g_progname.c_str());
        return 1;
    }
    pc += 5;
    uint32_t datalen = read_nibbles(pc, 5);
    uint32_t codeend = pc + datalen;
    pc += 5;
    uint32_t magic = read_nibbles(pc, 5);
    pc += 5;
    if (magic != GCCLDD_MAGIC) {
        std::fprintf(stdout, "%s: wrong magic number\n", g_progname.c_str());
        return 1;
    }

    std::vector<std::string> libnames;
    libnames.push_back("main");
    for (std::size_t i = 0; i < libs.size(); ++i) {
        std::fprintf(stdout, "Need shared library %zu: `%s'\n", i, libs[i].name.c_str());
        libnames.push_back(libs[i].name);
    }

    uint32_t headlen = read_nibbles(pc, 5);
    std::fprintf(stdout, "header length 0x%05" PRIX32 "\n", headlen);

    uint32_t codestart = headlen + pc;
    uint32_t headoff = pc + 5;

    std::string loader;
    pc = codeend;
    if (DOIDNT == read_nibbles(pc, 5)) {
        pc += 5;
        uint32_t idlen = read_nibbles(pc, 2);
        pc += 2;
        loader.reserve(idlen);
        for (uint32_t i = 0; i < idlen; ++i) {
            loader.push_back(static_cast<char>(read_nibbles(pc, 2)));
            pc += 2;
        }
    }

    if (!loader.empty()) {
        std::fprintf(stdout, "Loader: `%s'\n", loader.c_str());
    }

    pc = headoff;
    uint32_t base = read_nibbles(pc, 5);
    pc += 5;
    std::fprintf(stdout, "start address 0x%05" PRIX32 "\n", base);

    std::vector<uint32_t> relocs;
    uint32_t offset = 0;
    while ((offset = read_nibbles(pc, 5)) != 0u) {
        pc += 5;
        relocs.push_back(offset);
    }
    pc += 5;
    for (std::size_t i = 0; i < relocs.size(); ++i) {
        std::fprintf(stdout, "Reloc %zu: at 0x%05" PRIX32 "\n", i, relocs[i]);
    }

    if (!loader.empty()) {
        pc += 5u;
        pc += 5u * static_cast<uint32_t>(libs.size());
        pc += 5u;

        std::vector<BinImport> imports;
        while (read_nibbles(pc, 2) != 0u) {
            BinImport imp;
            imp.libnum = static_cast<int>((read_nibbles(pc, 2) - 1u) / 5u);
            pc += 2;
            imp.liboff = read_nibbles(pc, 5);
            pc += 5;
            imp.offset = read_nibbles(pc, 5);
            pc += 5;
            imports.push_back(imp);
        }
        pc += 2;

        for (auto &sh : libs) {
            while (read_nibbles(pc, 2) != 0u) {
                BinImport imp;
                imp.libnum = static_cast<int>((read_nibbles(pc, 2) - 1u) / 5u);
                pc += 2;
                imp.liboff = read_nibbles(pc, 5);
                pc += 5;
                sh.imports.push_back(imp);
            }
            pc += 2;
        }

        if (!imports.empty()) {
            std::fprintf(stdout, "`%s' imports:\n", libnames[0].c_str());
        }
        for (std::size_t i = 0; i < imports.size(); ++i) {
            const auto &imp = imports[i];
            const char *target = (imp.libnum >= 0 && static_cast<std::size_t>(imp.libnum) < libnames.size())
                                     ? libnames[static_cast<std::size_t>(imp.libnum)].c_str()
                                     : "<unknown>";
            std::fprintf(stdout, "Import %zu: at 0x%05" PRIX32 " offset 0x%05" PRIX32 " into `%s'\n",
                         i, imp.offset, imp.liboff, target);
        }

        for (const auto &sh : libs) {
            std::fprintf(stdout, "`%s' imports:\n", sh.name.c_str());
            for (std::size_t j = 0; j < sh.imports.size(); ++j) {
                const auto &imp = sh.imports[j];
                const char *target = (imp.libnum >= 0 && static_cast<std::size_t>(imp.libnum) < libnames.size())
                                         ? libnames[static_cast<std::size_t>(imp.libnum)].c_str()
                                         : "<unknown>";
                std::fprintf(stdout, "Import %zu: offset 0x%05" PRIX32 " into `%s'\n",
                             j, imp.liboff, target);
            }
        }
    } else {
        std::vector<uint32_t> sh_imports;
        while (pc < codestart) {
            sh_imports.push_back(read_nibbles(pc, 5));
            pc += 5;
        }
        for (std::size_t i = 0; i < sh_imports.size(); ++i) {
            std::fprintf(stdout, "Import %zu: at 0x%05" PRIX32 "\n", i, sh_imports[i]);
        }
    }

    std::fprintf(stdout, "Code len: 0x%05" PRIX32 "\n", codeend - codestart);
    dump_code(codestart, codeend);
    g_code.clear();
    return 0;
}

} // namespace

extern "C" unsigned int read_nibble(unsigned long addr) {
    std::size_t byte_idx = static_cast<std::size_t>(addr >> 1);
    if (byte_idx >= g_code.size()) {
        return 0u;
    }
    unsigned int nib = g_code[byte_idx];
    if (addr & 1ul) {
        return (nib >> 4) & 0x0Fu;
    }
    return nib & 0x0Fu;
}

int main(int argc, char **argv) {
    g_progname = std::filesystem::path(argc > 0 && argv[0] ? argv[0] : "objdump").filename().string();

    const char *objname = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--hp") == 0) {
            disassembler_mode = HP_MNEMONICS;
        } else if (std::strcmp(argv[i], "--class") == 0) {
            disassembler_mode = CLASS_MNEMONICS;
        } else if (std::strcmp(argv[i], "-h") == 0 || std::strcmp(argv[i], "--help") == 0) {
            std::fprintf(stderr, "usage: %s [--class|--hp] <object-or-binary-file>\n", g_progname.c_str());
            return 0;
        } else {
            objname = argv[i];
        }
    }

    if (!objname) {
        std::fprintf(stderr, "usage: %s [--class|--hp] <object-or-binary-file>\n", g_progname.c_str());
        return 1;
    }

    std::ifstream in(objname, std::ios::in | std::ios::binary);
    if (!in) {
        std::fprintf(stderr, "%s: can't open `%s'\n", g_progname.c_str(), objname);
        return 1;
    }

    hp48::BinaryReader probe(in);
    uint32_t magic = 0;
    if (!probe.read_u32(magic)) {
        std::fprintf(stderr, "%s: can't read magic number\n", g_progname.c_str());
        return 1;
    }

    if (magic == CLLD_OBJECT_MAGIC) {
        return dump_object_file(in);
    }

    in.clear();
    in.seekg(0, std::ios::beg);
    char hpstr[8] = {};
    if (!in.read(hpstr, 8)) {
        std::fprintf(stderr, "%s: can't read HPHP48/HPHP49 header\n", g_progname.c_str());
        return 1;
    }

    if (std::strncmp(hpstr, "HPHP48-", 7) == 0 || std::strncmp(hpstr, "HPHP49-", 7) == 0) {
        return dump_hp_binary(in, hpstr);
    }

    std::fprintf(stdout, "%s: unknown object format\n", g_progname.c_str());
    return 1;
}
