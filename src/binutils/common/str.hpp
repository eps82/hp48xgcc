#ifndef HP48XGCC_BINUTILS_STR_HPP
#define HP48XGCC_BINUTILS_STR_HPP

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <string>

namespace hp48 {
class BinaryWriter;
class BinaryReader;
} // namespace hp48

// Clean-room ISO C++17 string class replacing legacy LKV::Str.
// Backed by std::string (embedded-NUL safe, arbitrary length).
class Str {
public:
    static constexpr std::size_t npos = std::string::npos;

    bool fail = false;

    Str() = default;
    explicit Str(std::size_t length) : data_(length, '\0') {}
    Str(const char *text) : data_(text ? text : "") {}
    Str(const char *text, std::size_t length) : data_(text ? text : "", text ? length : 0) {}
    Str(const std::string &s) : data_(s) {}
    Str(std::string &&s) : data_(std::move(s)) {}
    Str(const Str &) = default;
    Str(Str &&) noexcept = default;
    ~Str() = default;

    Str &operator=(const Str &) = default;
    Str &operator=(Str &&) noexcept = default;
    Str &operator=(const char *text) {
        data_ = text ? text : "";
        fail = false;
        return *this;
    }

    bool operator==(const Str &rv) const { return data_ == rv.data_; }
    bool operator!=(const Str &rv) const { return data_ != rv.data_; }
    bool operator==(const char *p) const { return data_ == (p ? p : ""); }
    bool operator!=(const char *p) const { return !(*this == p); }
    bool operator<(const Str &rv) const { return data_ < rv.data_; }
    bool operator<=(const Str &rv) const { return data_ <= rv.data_; }
    bool operator>(const Str &rv) const { return data_ > rv.data_; }
    bool operator>=(const Str &rv) const { return data_ >= rv.data_; }

    const std::string &std_str() const { return data_; }
    std::string &std_str() { return data_; }
    const char *c_str() const { return data_.c_str(); }
    char *data() { return data_.data(); }
    const char *data() const { return data_.data(); }

    // Substring operations (matching historical CLASS/CLLD conventions)
    Str sub(std::size_t from, std::size_t to) const;
    Str before(std::size_t to) const { return sub(0, to); }
    Str after(std::size_t from) const {
        // Unsigned wrap-around: after(npos) == after(0 - 1) == sub(0, len)
        std::size_t start = from + 1;
        return sub(start, data_.size());
    }
    Str left(std::size_t chars) const { return sub(0, chars); }
    Str right(std::size_t chars) const {
        if (chars >= data_.size()) {
            return *this;
        }
        return sub(data_.size() - chars, data_.size());
    }

    // Concatenation
    Str operator+(const Str &rv) const {
        Str res(*this);
        res.data_ += rv.data_;
        return res;
    }
    Str operator+(char rv) const {
        Str res(*this);
        res.data_.push_back(rv);
        return res;
    }
    Str &operator+=(char c) {
        data_.push_back(c);
        return *this;
    }
    Str &operator+=(const Str &rv) {
        data_ += rv.data_;
        return *this;
    }

    // Searching
    std::size_t index(char match, std::size_t offset = 0) const {
        return data_.find(match, offset);
    }
    std::size_t index(const Str &match, std::size_t offset = 0) const {
        return data_.find(match.data_, offset);
    }
    std::size_t rindex(char match) const {
        return data_.rfind(match);
    }

    // Inspection & mutation
    void clear() {
        data_.clear();
        fail = false;
    }
    bool empty() const { return data_.empty(); }
    std::size_t length() const { return data_.size(); }

    char chr(std::size_t offset) const {
        return (offset < data_.size()) ? data_[offset] : '\0';
    }

    int compare(const Str &rv) const {
        int c = data_.compare(rv.data_);
        return (c < 0) ? -1 : ((c > 0) ? 1 : 0);
    }

    uint32_t val() const;
    uint64_t vall() const;
    double fval() const;

    Str next_word();
    Str &to_upper();
    Str &to_lower();

    // Decodes octal "\ooo" escape sequences (and "\\") in-place.
    void implode_escape_sequences();

private:
    std::string data_;
};

inline Str operator+(const char *lv, const Str &rv) {
    Str res(lv ? lv : "");
    res += rv;
    return res;
}

Str NtoStr(uint64_t val, int width = 0);

std::ostream &operator<<(std::ostream &o, const Str &s);
hp48::BinaryWriter &operator<<(hp48::BinaryWriter &out, const Str &s);
hp48::BinaryReader &operator>>(hp48::BinaryReader &in, Str &s);

#endif // HP48XGCC_BINUTILS_STR_HPP
