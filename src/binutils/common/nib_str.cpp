#include "nib_str.hpp"
#include "binary_io.hpp"

#include <cstring>

void NibStr::insert(uint32_t offset, const NibStr &replacement) {
    uint32_t o = 0;
    uint32_t l = replacement.length();

    while (l >= 16u) {
        poke(offset + o, replacement.peek(o, 16), 16);
        o += 16u;
        l -= 16u;
    }

    if (l > 0u) {
        poke(offset + o, replacement.peek(o, static_cast<int>(l)), static_cast<int>(l));
    }
}

void NibStr::poke(uint32_t offset, uint64_t val, int nibs) {
    if (nibs <= 0) {
        return;
    }

    std::size_t byte_idx = offset >> 1;
    bool high_nib = (offset & 1u) != 0u;

    for (int i = 0; i < nibs; ++i) {
        uint8_t nib = static_cast<uint8_t>(val & 0x0Fu);
        if (high_nib) {
            bytes_[byte_idx] = static_cast<uint8_t>((bytes_[byte_idx] & 0x0Fu) | (nib << 4));
            high_nib = false;
            ++byte_idx;
        } else {
            bytes_[byte_idx] = static_cast<uint8_t>((bytes_[byte_idx] & 0xF0u) | nib);
            high_nib = true;
        }
        val >>= 4;
    }
}

uint64_t NibStr::peek(uint32_t offset, int nibs) const {
    if (nibs <= 0) {
        return 0;
    }

    uint32_t pos = offset + static_cast<uint32_t>(nibs - 1);
    std::size_t byte_idx = pos >> 1;
    bool high_nib = (pos & 1u) != 0u;
    uint64_t v = 0;

    for (int i = 0; i < nibs; ++i) {
        v <<= 4;
        if (high_nib) {
            v |= static_cast<uint64_t>((bytes_[byte_idx] >> 4) & 0x0Fu);
            high_nib = false;
        } else {
            v |= static_cast<uint64_t>(bytes_[byte_idx] & 0x0Fu);
            high_nib = true;
            if (byte_idx > 0) {
                --byte_idx;
            }
        }
    }
    return v;
}

NibStr NibStr::operator+(const NibStr &rv) const {
    NibStr res(*this);
    res += rv;
    return res;
}

NibStr &NibStr::operator+=(const NibStr &rv) {
    uint32_t rv_nibs = rv.length();
    if (rv_nibs == 0u) {
        return *this;
    }

    if (even_) {
        bytes_.insert(bytes_.end(), rv.bytes_.begin(), rv.bytes_.end());
        even_ = rv.even_;
    } else {
        std::size_t old_bytes = bytes_.size();
        std::size_t new_bytes = (static_cast<std::size_t>(length()) + rv_nibs + 1u) >> 1;
        bytes_.resize(new_bytes, 0u);

        std::size_t dst = old_bytes - 1u;
        std::size_t src = 0u;
        bool dst_high = true;
        uint8_t src_byte = rv.bytes_[src++];

        for (uint32_t i = 0; i < rv_nibs; ++i) {
            if (dst_high) {
                bytes_[dst] = static_cast<uint8_t>((bytes_[dst] & 0x0Fu) | ((src_byte & 0x0Fu) << 4));
                dst_high = false;
                ++dst;
            } else {
                bytes_[dst] = static_cast<uint8_t>((bytes_[dst] & 0xF0u) | ((src_byte >> 4) & 0x0Fu));
                dst_high = true;
                if (src < rv.bytes_.size()) {
                    src_byte = rv.bytes_[src++];
                }
            }
        }
        even_ = !rv.even_;
    }
    return *this;
}

hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const NibStr &n) {
    out.write_bool(n.even_);
    uint32_t byte_len = static_cast<uint32_t>(n.bytes_.size());
    out.write_u32(byte_len);
    out.write_bytes(n.bytes_.data(), byte_len);
    return out;
}

hp48::BinaryReader &operator>>(hp48::BinaryReader &in, NibStr &n) {
    n.clear();
    if (!in.read_bool(n.even_)) {
        n.fail = true;
        return in;
    }
    uint32_t byte_len = 0;
    if (!in.read_u32(byte_len)) {
        n.fail = true;
        return in;
    }
    if (byte_len > 64u * 1024u * 1024u) {
        in.set_fail();
        n.fail = true;
        return in;
    }
    n.bytes_.resize(byte_len, 0u);
    if (byte_len > 0 && !in.read_bytes(n.bytes_.data(), byte_len)) {
        n.fail = true;
        return in;
    }
    return in;
}
