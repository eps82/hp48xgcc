#ifndef HP48XGCC_BINUTILS_NIB_STR_HPP
#define HP48XGCC_BINUTILS_NIB_STR_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace hp48 {
class BinaryWriter;
class BinaryReader;
} // namespace hp48

// Packed 4-bit Saturn nibble string (little-endian nibble order within each byte:
// even nibble index = low 4 bits, odd nibble index = high 4 bits).
// Modernized C++17 port of Lutz Vieweg's public-domain NibStr.
class NibStr {
public:
    bool fail = false;

    NibStr() = default;
    explicit NibStr(uint32_t nibs)
        : bytes_((static_cast<std::size_t>(nibs) + 1u) >> 1, 0u),
          even_((nibs & 1u) == 0u) {}
    NibStr(uint64_t value, int nibs)
        : bytes_((static_cast<std::size_t>(nibs) + 1u) >> 1, 0u),
          even_((nibs & 1) == 0) {
        poke(0, value, nibs);
    }

    uint32_t length() const {
        uint32_t tmp = static_cast<uint32_t>(bytes_.size() * 2u);
        return even_ ? tmp : (tmp - 1u);
    }

    std::size_t byte_length() const { return bytes_.size(); }
    const uint8_t *bytes() const { return bytes_.data(); }
    const char *raw_chars() const { return reinterpret_cast<const char *>(bytes_.data()); }

    void poke(uint32_t offset, uint64_t val, int nibs);
    uint64_t peek(uint32_t offset, int nibs) const;

    NibStr operator+(const NibStr &rv) const;
    NibStr &operator+=(const NibStr &rv);

    void clear() {
        bytes_.clear();
        even_ = true;
        fail = false;
    }

    void insert(uint32_t offset, const NibStr &replacement);

    friend hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const NibStr &n);
    friend hp48::BinaryReader &operator>>(hp48::BinaryReader &in, NibStr &n);

private:
    std::vector<uint8_t> bytes_;
    bool even_ = true;
};

hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const NibStr &n);
hp48::BinaryReader &operator>>(hp48::BinaryReader &in, NibStr &n);

#endif // HP48XGCC_BINUTILS_NIB_STR_HPP
