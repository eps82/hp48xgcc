#include "binary_io.hpp"
#include "compat_error.hpp"
#include "fp_support.h"
#include "nib_str.hpp"
#include "object.hpp"
#include "source_line.hpp"
#include "str.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                           \
    do {                                                                                      \
        if (!(cond)) {                                                                        \
            std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " #cond << "\n";      \
            ++g_failures;                                                                     \
        }                                                                                     \
    } while (0)

void test_str() {
    Str s("Hello, World!");
    CHECK(s.length() == 13);
    CHECK(s.chr(0) == 'H');
    CHECK(s.chr(12) == '!');
    CHECK(s.chr(100) == '\0'); // Out-of-bounds safe

    CHECK(s.before(5) == "Hello");
    CHECK(s.after(6) == "World!");
    CHECK(s.after(Str::npos) == "Hello, World!"); // unsigned wrap: (0 - 1) + 1 == 0
    CHECK(s.left(5) == "Hello");
    CHECK(s.right(6) == "World!");
    CHECK(s.right(99) == "Hello, World!");
    CHECK(s.sub(7, 12) == "World");
    CHECK(s.sub(10, 5) == "");

    // Searching
    CHECK(s.index('o') == 4);
    CHECK(s.index('o', 5) == 8);
    CHECK(s.rindex('o') == 8);
    CHECK(s.index("World") == 7);
    CHECK(s.index('z') == Str::npos);

    // Embedded NUL bytes (required by CLASS macro expansion)
    Str mac;
    mac += "line1";
    mac += '\0';
    mac += "line2";
    mac += '\0';
    CHECK(mac.length() == 12);
    std::size_t nul1 = mac.index('\0');
    CHECK(nul1 == 5);
    CHECK(mac.before(nul1) == "line1");
    Str rest = mac.after(nul1);
    CHECK(rest.before(rest.index('\0')) == "line2");

    // Numeric parsing (decimal, hex, binary)
    CHECK(Str("12345").val() == 12345u);
    CHECK(Str("0x1a2B").vall() == 0x1a2bu);
    CHECK(Str("0xDEADBEEFCAFEBABE").vall() == 0xDEADBEEFCAFEBABEULL);
    CHECK(Str("0b101101").val() == 45u);
    CHECK(Str("abc").val() == 0u);

    // Case conversion & next_word
    Str u("AbC_123");
    u.to_upper();
    CHECK(u == "ABC_123");
    u.to_lower();
    CHECK(u == "abc_123");

    Str words("   first\tsecond   third");
    CHECK(words.next_word() == "first");
    CHECK(words.next_word() == "second");
    CHECK(words.next_word() == "third");
    CHECK(words.next_word() == "");

    // Octal escape sequence implosion (matching saturn_output_ascii)
    Str esc("A\\042B\\134C\\000D\\377");
    esc.implode_escape_sequences();
    CHECK(esc.length() == 8);
    CHECK(esc.chr(0) == 'A');
    CHECK(esc.chr(1) == '"');
    CHECK(esc.chr(2) == 'B');
    CHECK(esc.chr(3) == '\\');
    CHECK(esc.chr(4) == 'C');
    CHECK(esc.chr(5) == '\0');
    CHECK(esc.chr(6) == 'D');
    CHECK(static_cast<uint8_t>(esc.chr(7)) == 0xFFu);

    CHECK(NtoStr(42) == "42");
}

void test_nibstr() {
    // 5-nibble (odd) value
    NibStr a(0x02d9du, 5);
    CHECK(a.length() == 5);
    CHECK(a.byte_length() == 3);
    CHECK(a.peek(0, 5) == 0x02d9du);
    CHECK(a.peek(0, 1) == 0xdu);
    CHECK(a.peek(1, 1) == 0x9u);
    CHECK(a.peek(4, 1) == 0x0u);

    // Odd + odd -> even (5 + 5 = 10 nibbles)
    NibStr b(0x0312bu, 5);
    NibStr c = a + b;
    CHECK(c.length() == 10);
    CHECK(c.byte_length() == 5);
    CHECK(c.peek(0, 5) == 0x02d9du);
    CHECK(c.peek(5, 5) == 0x0312bu);

    // Even + odd -> odd
    NibStr d(0xABu, 2);
    NibStr e = d + a;
    CHECK(e.length() == 7);
    CHECK(e.peek(0, 2) == 0xABu);
    CHECK(e.peek(2, 5) == 0x02d9du);

    // Odd + even -> odd
    NibStr f = a + d;
    CHECK(f.length() == 7);
    CHECK(f.peek(0, 5) == 0x02d9du);
    CHECK(f.peek(5, 2) == 0xABu);

    // 64-bit (16-nibble) poke/peek at odd offset
    NibStr big(20);
    big.poke(3, 0xFEDCBA9876543210ULL, 16);
    CHECK(big.peek(3, 16) == 0xFEDCBA9876543210ULL);

    // Insert across boundary
    NibStr rep(0x12345u, 5);
    big.insert(1, rep);
    CHECK(big.peek(1, 5) == 0x12345u);
}

void test_object_serialization() {
    ObjectFile out_obj;
    out_obj.name = "test_mod.o";
    out_obj.shared = false;
    out_obj.relocs.emplace_back(0x12u);
    out_obj.relocs.emplace_back(0x345u);
    out_obj.imports.emplace_back(0x20u, 5, "_printf", true);

    Symbol sym_fn("_main", uint64_t{0x10u});
    sym_fn.numerical = false;
    out_obj.exports[sym_fn.name] = sym_fn;

    Symbol sym_num("CONST_64", static_cast<uint64_t>(0x123456789ABCDEF0ULL));
    sym_num.numerical = true;
    out_obj.exports[sym_num.name] = sym_num;

    Symbol sym_flt("PI", 3.1415926535);
    sym_flt.numerical = true;
    out_obj.exports[sym_flt.name] = sym_flt;

    out_obj.body = NibStr(0x12345u, 5) + NibStr(0x6789u, 4); // 9 nibbles (odd)

    std::stringstream ss(std::ios::in | std::ios::out | std::ios::binary);
    {
        hp48::BinaryWriter writer(ss);
        writer << out_obj;
        CHECK(!writer.fail());
    }

    // Verify exact portable little-endian magic bytes ("DLLC" on wire = 0x434C4C44 LE)
    std::string raw = ss.str();
    CHECK(raw.size() >= 4);
    CHECK(static_cast<uint8_t>(raw[0]) == 0x44u);
    CHECK(static_cast<uint8_t>(raw[1]) == 0x4Cu);
    CHECK(static_cast<uint8_t>(raw[2]) == 0x4Cu);
    CHECK(static_cast<uint8_t>(raw[3]) == 0x43u);

    ss.seekg(0);
    ObjectFile in_obj;
    {
        hp48::BinaryReader reader(ss);
        reader >> in_obj;
        CHECK(!reader.fail());
    }

    CHECK(!in_obj.fail);
    CHECK(in_obj.name == "test_mod.o");
    CHECK(in_obj.shared == false);
    CHECK(in_obj.relocs.size() == 2);
    CHECK(in_obj.relocs.front().offset == 0x12u);
    CHECK(in_obj.relocs.back().offset == 0x345u);
    CHECK(in_obj.imports.size() == 1);
    CHECK(in_obj.imports.front().name == "_printf");
    CHECK(in_obj.imports.front().offset == 0x20u);
    CHECK(in_obj.imports.front().nibsize == 5);
    CHECK(in_obj.imports.front().reloc_demand == true);
    CHECK(in_obj.exports.size() == 3);
    CHECK(in_obj.exports["_main"].ivalue == 0x10u);
    CHECK(in_obj.exports["_main"].numerical == false);
    CHECK(in_obj.exports["CONST_64"].ivalue == 0x123456789ABCDEF0ULL);
    CHECK(in_obj.exports["CONST_64"].numerical == true);
    CHECK(in_obj.exports["PI"].isfloat == true);
    CHECK(std::fabs(in_obj.exports["PI"].fvalue - 3.1415926535) < 1e-12);
    CHECK(in_obj.body.length() == 9);
    CHECK(in_obj.body.peek(0, 5) == 0x12345u);
    CHECK(in_obj.body.peek(5, 4) == 0x6789u);
}

void test_fp_support() {
    const char *r1 = parse_real("3.14");
    CHECK(r1 != nullptr);
    CHECK(std::strlen(r1) == 16);
    CHECK(std::strcmp(r1, "0000000000004130") == 0);

    const char *r2 = parse_real("-1.5E-2");
    CHECK(r2 != nullptr);
    CHECK(std::strlen(r2) == 16);
    // exp = -2 -> 1000 - 2 = 998 -> reversed "899", mantissa 150000000000 -> reversed "000000000051", sign '9'
    CHECK(std::strcmp(r2, "8990000000000519") == 0);

    const char *er = parse_ereal("3.14E-10");
    CHECK(er != nullptr);
    CHECK(std::strlen(er) == 21);
    CHECK(std::strcmp(er, "099990000000000004130") == 0);
}

void test_source_line() {
    SourceLine sl("lbl", "MOVE", "wp", "a\x01""b\x01");
    CHECK(sl.alp_ext == 1);
    CHECK(sl.num_ext == -1);

    SourceLine sl2("", "DCR", "5", "0\x01");
    CHECK(sl2.num_ext == 4);

    SourceLine sl3("", "MOVE", "ao", "#foo\x01""d0\x01");
    CHECK(sl3.alp_ext == -2);
}

} // namespace

int main() {
    test_str();
    test_nibstr();
    test_object_serialization();
    test_fp_support();
    test_source_line();

    if (g_failures == 0) {
        std::cout << "All binutils common unit tests passed.\n";
        return 0;
    }
    std::cerr << g_failures << " unit test check(s) failed.\n";
    return 1;
}
