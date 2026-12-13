#include "str.hpp"
#include "binary_io.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ostream>

Str Str::sub(std::size_t from, std::size_t to) const {
    if (from >= data_.size() || to <= from) {
        return Str();
    }
    if (to > data_.size()) {
        to = data_.size();
    }
    return Str(data_.substr(from, to - from));
}

uint64_t Str::vall() const {
    std::size_t i = 0;
    while (i < data_.size() && (data_[i] == ' ' || data_[i] == '\t')) {
        ++i;
    }
    if (i >= data_.size()) {
        return 0;
    }

    uint64_t acc = 0;
    if (data_[i] == '0' && i + 1 < data_.size() && (data_[i + 1] == 'x' || data_[i + 1] == 'X')) {
        i += 2;
        while (i < data_.size()) {
            char c = data_[i];
            uint64_t digit = 0;
            if (c >= '0' && c <= '9') {
                digit = static_cast<uint64_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                digit = static_cast<uint64_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                digit = static_cast<uint64_t>(c - 'A' + 10);
            } else {
                break;
            }
            acc = (acc << 4) | digit;
            ++i;
        }
        return acc;
    }

    if (data_[i] == '0' && i + 1 < data_.size() && (data_[i + 1] == 'b' || data_[i + 1] == 'B')) {
        i += 2;
        while (i < data_.size()) {
            char c = data_[i];
            if (c == '0' || c == '1') {
                acc = (acc << 1) | static_cast<uint64_t>(c - '0');
            } else {
                break;
            }
            ++i;
        }
        return acc;
    }

    while (i < data_.size()) {
        char c = data_[i];
        if (c >= '0' && c <= '9') {
            acc = acc * 10u + static_cast<uint64_t>(c - '0');
        } else {
            break;
        }
        ++i;
    }
    return acc;
}

uint32_t Str::val() const {
    return static_cast<uint32_t>(vall());
}

double Str::fval() const {
    return std::strtod(data_.c_str(), nullptr);
}

Str Str::next_word() {
    std::size_t start = 0;
    while (start < data_.size() && (data_[start] == ' ' || data_[start] == '\t')) {
        ++start;
    }
    if (start >= data_.size()) {
        data_.clear();
        return Str();
    }
    std::size_t end = start;
    while (end < data_.size() && data_[end] != ' ' && data_[end] != '\t' &&
           data_[end] != '\r' && data_[end] != '\n') {
        ++end;
    }
    Str word(data_.substr(start, end - start));
    data_.erase(0, end);
    return word;
}

Str &Str::to_upper() {
    for (char &c : data_) {
        if (c >= 'a' && c <= 'z') {
            c = static_cast<char>(c - ('a' - 'A'));
        }
    }
    return *this;
}

Str &Str::to_lower() {
    for (char &c : data_) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c + ('a' - 'A'));
        }
    }
    return *this;
}

void Str::implode_escape_sequences() {
    std::string out;
    out.reserve(data_.size());
    for (std::size_t i = 0; i < data_.size(); ++i) {
        if (data_[i] == '\\' && i + 1 < data_.size()) {
            char next = data_[i + 1];
            if (next >= '0' && next <= '7') {
                unsigned int val = 0;
                int count = 0;
                while (count < 3 && i + 1 < data_.size() &&
                       data_[i + 1] >= '0' && data_[i + 1] <= '7') {
                    val = (val << 3) | static_cast<unsigned int>(data_[i + 1] - '0');
                    ++i;
                    ++count;
                }
                out.push_back(static_cast<char>(val & 0xFFu));
            } else if (next == '\\' || next == '"') {
                out.push_back(next);
                ++i;
            } else {
                out.push_back(data_[i]);
            }
        } else {
            out.push_back(data_[i]);
        }
    }
    data_ = std::move(out);
}

Str NtoStr(uint64_t val, int width) {
    std::string s = std::to_string(val);
    if (width > 0 && static_cast<int>(s.size()) < width) {
        s.insert(0, static_cast<std::size_t>(width) - s.size(), ' ');
    }
    return Str(std::move(s));
}

std::ostream &operator<<(std::ostream &o, const Str &s) {
    return o.write(s.data(), static_cast<std::streamsize>(s.length()));
}

hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const Str &s) {
    uint32_t len = static_cast<uint32_t>(s.length());
    out.write_u32(len);
    out.write_bytes(s.data(), len);
    return out;
}

hp48::BinaryReader &operator>>(hp48::BinaryReader &in, Str &s) {
    s.clear();
    uint32_t len = 0;
    if (!in.read_u32(len)) {
        s.fail = true;
        return in;
    }
    if (len > 64u * 1024u * 1024u) {
        in.set_fail();
        s.fail = true;
        return in;
    }
    std::string buf(len, '\0');
    if (len > 0 && !in.read_bytes(buf.data(), len)) {
        s.fail = true;
        return in;
    }
    s = Str(std::move(buf));
    return in;
}
