// CLLD - Relocating static and dynamic linker for HP48/HP49 Saturn programs.
// Original code by Lutz Vieweg (1994), public domain.
// Modernized to ISO C++17 (64-bit clean, no LKV dependency, fixed-width I/O).

#include "clld.hpp"
#include "binary_io.hpp"
#include "compat_error.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <list>
#include <string>
#include <vector>

namespace {

std::string json_escape(const std::string &s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char ch : s) {
        if (ch == '"') out += "\\\"";
        else if (ch == '\\') out += "\\\\";
        else if (ch == '\n') out += "\\n";
        else if (ch == '\r') out += "\\r";
        else if (ch == '\t') out += "\\t";
        else if (ch >= 0x20) out.push_back(static_cast<char>(ch));
    }
    return out;
}

bool write_debug_map(const std::string &path,
                     const ObjectFile &resobj,
                     uint32_t code_size,
                     bool hp49_target) {
    std::ofstream out(path, std::ios::out | std::ios::trunc);
    if (out.fail()) {
        std::cerr << "ERROR: unable to open debug map '" << path << "' for writing\n";
        return false;
    }

    // Sort lines by nibble offset
    std::vector<DebugLineEntry> lines = resobj.debug_lines;
    std::sort(lines.begin(), lines.end(), [](const DebugLineEntry &a, const DebugLineEntry &b) {
        return a.offset < b.offset;
    });

    out << "{\n";
    out << "  \"version\": 2,\n";
    out << "  \"format\": \"hp48xgcc-debug-map\",\n";
    out << "  \"target\": \"" << (hp49_target ? "hp49" : "hp48") << "\",\n";
    out << "  \"codeSize\": " << code_size << ",\n";

    out << "  \"files\": [";
    for (std::size_t i = 0; i < resobj.debug_files.size(); ++i) {
        if (i > 0) out << ", ";
        out << "\"" << json_escape(resobj.debug_files[i].std_str()) << "\"";
    }
    out << "],\n";

    out << "  \"functions\": [\n";
    for (std::size_t i = 0; i < resobj.debug_funcs.size(); ++i) {
        const auto &fn = resobj.debug_funcs[i];
        out << "    {\"name\": \"" << json_escape(fn.name.std_str()) << "\""
            << ", \"file\": " << fn.file_idx
            << ", \"line\": " << fn.start_line
            << ", \"start\": " << fn.start_offset
            << ", \"end\": " << fn.end_offset
            << ", \"frameSize\": " << fn.frame_size
            << ", \"leaf\": " << (fn.is_leaf ? "true" : "false") << "}";
        if (i + 1 < resobj.debug_funcs.size()) out << ",";
        out << "\n";
    }
    out << "  ],\n";

    out << "  \"lines\": [\n";
    for (std::size_t i = 0; i < lines.size(); ++i) {
        uint32_t start = lines[i].offset;
        uint32_t end = (i + 1 < lines.size()) ? lines[i + 1].offset : code_size;
        // Clamp end to the enclosing function's end_offset if applicable
        for (const auto &fn : resobj.debug_funcs) {
            if (start >= fn.start_offset && start < fn.end_offset) {
                if (end > fn.end_offset) {
                    end = fn.end_offset;
                }
                break;
            }
        }
        if (end < start) end = start;
        out << "    {\"file\": " << lines[i].file_idx
            << ", \"line\": " << lines[i].line
            << ", \"start\": " << start
            << ", \"end\": " << end << "}";
        if (i + 1 < lines.size()) out << ",";
        out << "\n";
    }
    out << "  ],\n";

    out << "  \"symbols\": [\n";
    bool first_sym = true;
    for (const auto &kv : resobj.exports) {
        if (kv.second.numerical || kv.second.isfloat) continue;
        if (!first_sym) out << ",\n";
        first_sym = false;
        out << "    {\"name\": \"" << json_escape(kv.first.std_str()) << "\""
            << ", \"offset\": " << kv.second.ivalue << "}";
    }
    if (!first_sym) out << "\n";
    out << "  ],\n";

    out << "  \"stabs\": [\n";
    for (std::size_t i = 0; i < resobj.debug_stabs.size(); ++i) {
        const auto &st = resobj.debug_stabs[i];
        int64_t val = st.value;
        bool is_addr = st.is_addr;
        // Resolve N_GSYM (32) global variables against exported _<name> symbols
        if (st.type == 32 && !is_addr) {
            std::string s = st.text.std_str();
            std::size_t colon = s.find(':');
            if (colon != std::string::npos && colon > 0) {
                Str sym_key("_" + s.substr(0, colon));
                auto it = resobj.exports.find(sym_key);
                if (it != resobj.exports.end() && !it->second.numerical && !it->second.isfloat) {
                    val = static_cast<int64_t>(it->second.ivalue);
                    is_addr = true;
                }
            }
        }
        out << "    {\"s\": \"" << json_escape(st.text.std_str()) << "\""
            << ", \"t\": " << static_cast<unsigned>(st.type)
            << ", \"d\": " << static_cast<unsigned>(st.desc)
            << ", \"v\": " << val
            << ", \"a\": " << (is_addr ? "true" : "false") << "}";
        if (i + 1 < resobj.debug_stabs.size()) out << ",";
        out << "\n";
    }
    out << "  ]\n";
    out << "}\n";

    return !out.fail();
}

int link_obs(std::list<InternalObjectFile> &obs, ObjectFile &resobj) {
    uint32_t aktoff = 0;

    for (auto &aktob : obs) {
        if (!aktob.used) {
            if (verbose) {
                std::cerr << "WARNING: file '" << aktob.name << "' will not be linked\n"
                             "         because none of its exported symbols were used\n";
            }
            continue;
        }

        if (!aktob.shared) {
            for (auto &aktrel : aktob.intrelocs) {
                if (aktrel.obj->shared) {
                    aktrel.shimport->offset += aktoff;
                } else {
                    uint32_t tmp = static_cast<uint32_t>(aktrel.obj->body.peek(aktrel.offset, 5));
                    tmp += aktoff;
                    aktrel.obj->body.poke(aktrel.offset, tmp, 5);
                }
            }

            for (auto &aktr : aktob.relocs) {
                aktr.offset += aktoff;
            }

            if (shared) {
                for (auto &akti : aktob.shimports) {
                    akti.offset += aktoff;
                }
            }

            for (auto &kv : aktob.exports) {
                if (!kv.second.numerical) {
                    kv.second.ivalue += aktoff;
                }
            }

            // Relocate optional debug metadata into resobj
            if (!aktob.debug_files.empty() || !aktob.debug_lines.empty() ||
                !aktob.debug_funcs.empty() || !aktob.debug_stabs.empty()) {
                std::vector<uint32_t> file_remap(aktob.debug_files.size(), 0);
                for (std::size_t i = 0; i < aktob.debug_files.size(); ++i) {
                    uint32_t mapped = static_cast<uint32_t>(resobj.debug_files.size());
                    for (std::size_t j = 0; j < resobj.debug_files.size(); ++j) {
                        if (resobj.debug_files[j] == aktob.debug_files[i]) {
                            mapped = static_cast<uint32_t>(j);
                            break;
                        }
                    }
                    if (mapped == resobj.debug_files.size()) {
                        resobj.debug_files.push_back(aktob.debug_files[i]);
                    }
                    file_remap[i] = mapped;
                }
                for (auto dl : aktob.debug_lines) {
                    dl.offset += aktoff;
                    if (dl.file_idx < file_remap.size()) {
                        dl.file_idx = file_remap[dl.file_idx];
                    }
                    resobj.debug_lines.push_back(dl);
                }
                for (auto df : aktob.debug_funcs) {
                    df.start_offset += aktoff;
                    df.end_offset += aktoff;
                    if (df.file_idx < file_remap.size()) {
                        df.file_idx = file_remap[df.file_idx];
                    }
                    resobj.debug_funcs.push_back(std::move(df));
                }
                for (auto st : aktob.debug_stabs) {
                    if (st.is_addr) {
                        st.value += static_cast<int64_t>(aktoff);
                    }
                    resobj.debug_stabs.push_back(std::move(st));
                }
            }

            aktoff += aktob.body.length();
        }
    }

    for (auto &aktob : obs) {
        if (aktob.used && !aktob.shared) {
            resobj.body += aktob.body;
            resobj.relocs.splice(resobj.relocs.end(), aktob.relocs);

            if (shared) {
                resobj.imports.splice(resobj.imports.end(), aktob.shimports);
            }
            for (const auto &kv : aktob.exports) {
                resobj.exports[kv.first] = kv.second;
            }
        }
    }

    return 0;
}

int read_objfile(std::list<InternalObjectFile> &obs,
                 const Str &name,
                 bool statf,
                 bool library) {
    std::ifstream f(name.std_str(), std::ios::in | std::ios::binary);
    if (f.fail()) {
        if (!library) {
            set_error("", "unable to open object-file '" + name + "'");
        }
        return 20;
    }

    obs.emplace_back();
    InternalObjectFile &ni = obs.back();

    hp48::BinaryReader in(f);
    in >> ni;

    if (ni.fail) {
        obs.pop_back();
        add_error("read_objfile() ", "cannot read object file '" + name + "'");
        return 20;
    }

    if (statf) {
        ni.shared = false;
    }

    if (shared) {
        ni.used = true;
    }

    for (const auto &r : ni.relocs) {
        ni.intrelocs.emplace_back(&ni, r.offset);
    }

    if (verbose) {
        std::cerr << "read '" << name << "', " << ni.relocs.size() << " relocs, "
                  << ni.imports.size() << " imports, "
                  << ni.exports.size() << " exports.\n";
    }

    return 0;
}

int next_arg(int &argc, const char **&aktarg, Str &p) {
    if (argc <= 1) {
        std::cerr << "missing parameter for option '" << *aktarg << "'\n";
        return -1;
    }
    ++aktarg;
    --argc;
    p = Str(*aktarg);
    return 0;
}

void print_syntax() {
    std::cerr << "clld [-v] [-hp49] [-g] [--debug-map <file.dbg.json>] [-o <target-filename>]\n"
                 "     [-static <*.slo-file>] [-shared] [-L<dir>] [-l<lib>] <object-file(s)>...\n";
}

} // namespace

extern const char *version_tag;

bool verbose = false;
bool shared = false;

int main(int argc, const char **argv) {
    Str dst_name = "a.out";
    bool hp49_target = false;
    bool emit_debug_map = false;
    Str debug_map_path;
    std::list<Str> lib_path;
    std::list<InternalObjectFile> obs;

    {
        const char **aktarg = argv;
        if (argc > 0) {
            --argc;
            ++aktarg;
        }
        while (argc > 0) {
            Str arg(*aktarg);

            if (arg.chr(0) != '-') {
                if (read_objfile(obs, arg, false, false)) {
                    disp_error();
                    return 20;
                }
            } else if (arg.chr(1) == 'L') {
                Str dir = arg.after(1);
                if (dir.empty()) {
                    if (next_arg(argc, aktarg, dir)) {
                        return 20;
                    }
                }
                lib_path.push_back(dir);
            } else if (arg.chr(1) == 'l') {
                Str libname = arg.after(1);
                if (libname.empty()) {
                    if (next_arg(argc, aktarg, libname)) {
                        return 20;
                    }
                }
                std::string filename = "lib" + libname.std_str() + ".slo";
                bool found = false;
                for (const auto &lib_dir : lib_path) {
                    std::filesystem::path candidate = std::filesystem::path(lib_dir.std_str()) / filename;
                    if (!read_objfile(obs, Str(candidate.string()), false, true)) {
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    set_error("library not found: ", libname);
                    disp_error();
                    return 21;
                }
            } else if (arg == "-o") {
                if (next_arg(argc, aktarg, dst_name)) {
                    return 20;
                }
            } else if (arg == "-h" || arg == "-?" || arg == "--help") {
                print_syntax();
                return 0;
            } else if (arg == "-v") {
                verbose = true;
            } else if (arg == "-shared") {
                shared = true;
            } else if (arg == "-hp49" || arg == "--hp49") {
                hp49_target = true;
            } else if (arg == "-hp48" || arg == "--hp48") {
                hp49_target = false;
            } else if (arg == "-g") {
                emit_debug_map = true;
            } else if (arg == "--debug-map") {
                emit_debug_map = true;
                if (next_arg(argc, aktarg, debug_map_path)) {
                    return 20;
                }
            } else if (arg == "-static") {
                Str on;
                if (next_arg(argc, aktarg, on)) {
                    return 20;
                }
                if (read_objfile(obs, on, true, false)) {
                    disp_error();
                    return 20;
                }
            } else {
                std::cerr << "unknown option '" << arg << "', type clld -h for help\n";
                return 20;
            }

            ++aktarg;
            --argc;
        }
    }

    if (verbose) {
        std::cerr << "clld " << (version_tag + 1) << "\nwritten by Lutz Vieweg 1994\n";
    }

    if (obs.empty()) {
        std::cerr << "you need to specify at least one object file to link\n";
        return 20;
    }

    if (shared) {
        for (const auto &p : obs) {
            if (p.shared) {
                std::cerr << "ERROR: shared libraries have to be built from static\n"
                             "       object-files only, cannot link '" << p.name << "'\n";
                return 20;
            }
        }
    } else {
        obs.front().used = true;
    }

    std::list<CodeImport> cimports;
    std::list<InternalObjectFile *> shlibs;

    if (resolve_references(obs, cimports, shlibs)) {
        std::cerr << "linkage failed due to unresolved references\n";
        return 20;
    }

    ObjectFile resobj;
    if (link_obs(obs, resobj)) {
        disp_error();
        return 20;
    }

    const uint32_t linked_code_size = resobj.body.length();
    if (!shared && emit_debug_map) {
        std::string map_out = debug_map_path.std_str();
        if (map_out.empty()) {
            std::filesystem::path p(dst_name.std_str());
            if (p.extension() == ".hp" || p.extension() == ".HP") {
                p.replace_extension(".dbg.json");
                map_out = p.string();
            } else {
                map_out = dst_name.std_str() + ".dbg.json";
            }
        }
        if (!write_debug_map(map_out, resobj, linked_code_size, hp49_target)) {
            return 20;
        }
        if (verbose) {
            std::cerr << "wrote debug map '" << map_out << "' ("
                      << resobj.debug_funcs.size() << " funcs, "
                      << resobj.debug_lines.size() << " lines)\n";
        }
    }

    if (shared) {
        resobj.shared = true;
        Str shl_name = dst_name + ".slo";
        // Store basename for on-calculator shared library variable name
        std::filesystem::path dst_path(dst_name.std_str());
        resobj.name = Str(dst_path.filename().string() + ".sl");

        std::ofstream shl_stream(shl_name.std_str(), std::ios::out | std::ios::binary | std::ios::trunc);
        if (shl_stream.fail()) {
            std::cerr << "ERROR: unable to open file '" << shl_name << "' for writing\n";
            return 20;
        }

        hp48::BinaryWriter shl(shl_stream);
        shl << resobj;

        if (verbose) {
            std::cerr << "wrote '" << shl_name << "', " << resobj.relocs.size() << " relocs, "
                      << resobj.imports.size() << " imports, "
                      << resobj.exports.size() << " exports.\n";
        }

        if (shl.fail()) {
            std::cerr << "ERROR: write to file '" << shl_name << "' failed\n";
            return 20;
        }
    }

    Str bin_name = dst_name;
    if (shared) {
        bin_name += ".sl";
    }

    {
        NibStr rdl;

        // Build relocation list
        {
            NibStr rlist(5u + static_cast<uint32_t>(resobj.relocs.size()) * 5u + 5u);
            rlist.poke(0, 0u, 5);

            uint32_t offset = 5u;
            for (const auto &aktrel : resobj.relocs) {
                rlist.poke(offset, aktrel.offset, 5);
                offset += 5u;
            }
            rlist.poke(offset, 0u, 5);
            rdl += rlist;
        }

        if (!shared) {
            // Base-address storage array
            {
                uint32_t count = static_cast<uint32_t>(shlibs.size());
                NibStr ba(5u + 5u * count + 5u);
                for (uint32_t o = 0; o < count + 1u; ++o) {
                    ba.poke(o * 5u, 0xFFFFFu, 5);
                }
                ba.poke((count + 1u) * 5u, 0u, 5);
                rdl += ba;
            }

            // Code-import list
            {
                NibStr cilist(static_cast<uint32_t>(cimports.size()) * (2u + 5u + 5u) + 2u);
                uint32_t offset = 0u;
                for (const auto &aktcimp : cimports) {
                    cilist.poke(offset, static_cast<uint64_t>(aktcimp.targetlib() * 5 + 1), 2);
                    offset += 2u;
                    cilist.poke(offset, aktcimp.liboff, 5);
                    offset += 5u;
                    cilist.poke(offset, aktcimp.offset, 5);
                    offset += 5u;
                }
                cilist.poke(offset, 0u, 2);
                rdl += cilist;
            }

            // Reference list for imports in shared libraries
            {
                NibStr rl;
                for (InternalObjectFile *aktshlib : shlibs) {
                    for (const auto &aktimp : aktshlib->shimports) {
                        rl += NibStr(static_cast<uint64_t>(aktimp.targetlib() * 5 + 1), 2);
                        rl += NibStr(aktimp.offset, 5);
                    }
                    rl += NibStr(0u, 2);
                }
                rdl += rl;
            }
        } else {
            // Shared library import list (in reverse order as expected by GCCLDD)
            NibStr ilist(static_cast<uint32_t>(resobj.imports.size()) * 5u);
            uint32_t offset = 0u;
            for (auto it = resobj.imports.rbegin(); it != resobj.imports.rend(); ++it) {
                ilist.poke(offset, it->offset, 5);
                offset += 5u;
            }
            rdl += ilist;
        }

        resobj.body = NibStr(rdl.length() + 5u, 5) + rdl + resobj.body;
    }

    // Dynamic linker magic word ("GCC0" -> 0x47430)
    resobj.body = NibStr(0x47430u, 5) + resobj.body;

    // Encapsulate in LibraryData object (DOEXT0 = 0x02b88)
    resobj.body = NibStr(0x02b88u, 5) +
                  NibStr(resobj.body.length() + 5u, 5) +
                  resobj.body;

    if (!shared) {
        // Append call to global name "GCCLDD" (HP48) or "GCCLDD49" (HP49G) (DOIDNT = 0x02e48)
        if (hp49_target) {
            resobj.body += NibStr(0x02e48u, 5) +
                           NibStr(0x08u, 2) +
                           NibStr(0x4c434347u, 8) +
                           NibStr(0x39344444u, 8);
        } else {
            resobj.body += NibStr(0x02e48u, 5) +
                           NibStr(0x06u, 2) +
                           NibStr(0x4c434347u, 8) +
                           NibStr(0x4444u, 4);
        }
    }

    // Prepend shared library names (reverse order for RPL stack)
    {
        NibStr shn;
        for (auto it = shlibs.rbegin(); it != shlibs.rend(); ++it) {
            InternalObjectFile *aktshlib = *it;
            shn += NibStr(0x02e48u, 5) +
                   NibStr(static_cast<uint64_t>(aktshlib->name.length()), 2);
            for (std::size_t i = 0; i < aktshlib->name.length(); ++i) {
                shn += NibStr(static_cast<uint8_t>(aktshlib->name.chr(i)), 2);
            }
        }
        resobj.body = shn + resobj.body;
    }

    // Encapsulate in DOCOL (0x02d9d) ... SEMI (0x0312b)
    resobj.body = NibStr(0x02d9du, 5) +
                  resobj.body +
                  NibStr(0x0312bu, 5);

    // Prepend calculator binary transfer header ("HPHP48-E" or "HPHP49-C")
    {
        NibStr ident(16u);
        ident.poke(0, 0x50485048u, 8); // "HPHP"
        if (hp49_target) {
            ident.poke(8, 0x432d3934u, 8); // "49-C"
        } else {
            ident.poke(8, 0x452d3834u, 8); // "48-E"
        }
        resobj.body = ident + resobj.body;
    }

    std::ofstream dst_stream(bin_name.std_str(), std::ios::out | std::ios::binary | std::ios::trunc);
    if (dst_stream.fail()) {
        std::cerr << "ERROR: unable to open file '" << bin_name << "' for writing\n";
        return 20;
    }

    dst_stream.write(resobj.body.raw_chars(), static_cast<std::streamsize>(resobj.body.byte_length()));
    if (dst_stream.fail()) {
        std::cerr << "ERROR: write to file '" << bin_name << "' failed\n";
        return 20;
    }

    if (verbose) {
        std::cerr << "wrote '" << bin_name << "', " << resobj.body.length() << " nibbles, "
                  << shlibs.size() << " shared libraries, " << resobj.relocs.size()
                  << " relocs.\n";
    }

    return 0;
}
