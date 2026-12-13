#include "binary_io.hpp"

#include <cstring>

namespace hp48 {

void BinaryWriter::write_u8(uint8_t v) {
    char b = static_cast<char>(v);
    out_.write(&b, 1);
}

void BinaryWriter::write_bool(bool v) {
    write_u8(v ? 1u : 0u);
}

void BinaryWriter::write_u32(uint32_t v) {
    uint8_t buf[4] = {
        static_cast<uint8_t>(v & 0xFFu),
        static_cast<uint8_t>((v >> 8) & 0xFFu),
        static_cast<uint8_t>((v >> 16) & 0xFFu),
        static_cast<uint8_t>((v >> 24) & 0xFFu),
    };
    out_.write(reinterpret_cast<const char *>(buf), sizeof(buf));
}

void BinaryWriter::write_i32(int32_t v) {
    write_u32(static_cast<uint32_t>(v));
}

void BinaryWriter::write_u64(uint64_t v) {
    uint8_t buf[8] = {
        static_cast<uint8_t>(v & 0xFFu),
        static_cast<uint8_t>((v >> 8) & 0xFFu),
        static_cast<uint8_t>((v >> 16) & 0xFFu),
        static_cast<uint8_t>((v >> 24) & 0xFFu),
        static_cast<uint8_t>((v >> 32) & 0xFFu),
        static_cast<uint8_t>((v >> 40) & 0xFFu),
        static_cast<uint8_t>((v >> 48) & 0xFFu),
        static_cast<uint8_t>((v >> 56) & 0xFFu),
    };
    out_.write(reinterpret_cast<const char *>(buf), sizeof(buf));
}

void BinaryWriter::write_f64(double v) {
    uint64_t bits = 0;
    static_assert(sizeof(double) == sizeof(uint64_t), "IEEE-754 64-bit double required");
    std::memcpy(&bits, &v, sizeof(bits));
    write_u64(bits);
}

void BinaryWriter::write_bytes(const void *data, std::size_t size) {
    if (size > 0) {
        out_.write(reinterpret_cast<const char *>(data), static_cast<std::streamsize>(size));
    }
}

bool BinaryReader::read_u8(uint8_t &v) {
    char b = 0;
    in_.read(&b, 1);
    if (in_.fail()) {
        failed_ = true;
        return false;
    }
    v = static_cast<uint8_t>(b);
    return true;
}

bool BinaryReader::read_bool(bool &v) {
    uint8_t raw = 0;
    if (!read_u8(raw)) {
        return false;
    }
    v = (raw != 0);
    return true;
}

bool BinaryReader::read_u32(uint32_t &v) {
    uint8_t buf[4] = {};
    in_.read(reinterpret_cast<char *>(buf), sizeof(buf));
    if (in_.fail()) {
        failed_ = true;
        return false;
    }
    v = static_cast<uint32_t>(buf[0]) |
        (static_cast<uint32_t>(buf[1]) << 8) |
        (static_cast<uint32_t>(buf[2]) << 16) |
        (static_cast<uint32_t>(buf[3]) << 24);
    return true;
}

bool BinaryReader::read_i32(int32_t &v) {
    uint32_t raw = 0;
    if (!read_u32(raw)) {
        return false;
    }
    v = static_cast<int32_t>(raw);
    return true;
}

bool BinaryReader::read_u64(uint64_t &v) {
    uint8_t buf[8] = {};
    in_.read(reinterpret_cast<char *>(buf), sizeof(buf));
    if (in_.fail()) {
        failed_ = true;
        return false;
    }
    v = static_cast<uint64_t>(buf[0]) |
        (static_cast<uint64_t>(buf[1]) << 8) |
        (static_cast<uint64_t>(buf[2]) << 16) |
        (static_cast<uint64_t>(buf[3]) << 24) |
        (static_cast<uint64_t>(buf[4]) << 32) |
        (static_cast<uint64_t>(buf[5]) << 40) |
        (static_cast<uint64_t>(buf[6]) << 48) |
        (static_cast<uint64_t>(buf[7]) << 56);
    return true;
}

bool BinaryReader::read_f64(double &v) {
    uint64_t bits = 0;
    if (!read_u64(bits)) {
        return false;
    }
    std::memcpy(&v, &bits, sizeof(v));
    return true;
}

bool BinaryReader::read_bytes(void *data, std::size_t size) {
    if (size == 0) {
        return true;
    }
    in_.read(reinterpret_cast<char *>(data), static_cast<std::streamsize>(size));
    if (in_.fail()) {
        failed_ = true;
        return false;
    }
    return true;
}

} // namespace hp48
