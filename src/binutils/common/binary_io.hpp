#ifndef HP48XGCC_BINUTILS_BINARY_IO_HPP
#define HP48XGCC_BINUTILS_BINARY_IO_HPP

#include <cstdint>
#include <istream>
#include <ostream>

namespace hp48 {

// Portable fixed-width little-endian binary writer for .o / .slo object files.
class BinaryWriter {
public:
    explicit BinaryWriter(std::ostream &out) : out_(out) {}

    void write_u8(uint8_t v);
    void write_bool(bool v);
    void write_u32(uint32_t v);
    void write_i32(int32_t v);
    void write_u64(uint64_t v);
    void write_f64(double v);
    void write_bytes(const void *data, std::size_t size);

    bool fail() const { return out_.fail(); }

private:
    std::ostream &out_;
};

// Portable fixed-width little-endian binary reader for .o / .slo object files.
class BinaryReader {
public:
    explicit BinaryReader(std::istream &in) : in_(in) {}

    bool read_u8(uint8_t &v);
    bool read_bool(bool &v);
    bool read_u32(uint32_t &v);
    bool read_i32(int32_t &v);
    bool read_u64(uint64_t &v);
    bool read_f64(double &v);
    bool read_bytes(void *data, std::size_t size);

    bool fail() const { return in_.fail() || failed_; }
    void set_fail() { failed_ = true; }
    bool has_more() { return !fail() && in_.peek() != std::char_traits<char>::eof(); }

private:
    std::istream &in_;
    bool failed_ = false;
};

} // namespace hp48

#endif // HP48XGCC_BINUTILS_BINARY_IO_HPP
