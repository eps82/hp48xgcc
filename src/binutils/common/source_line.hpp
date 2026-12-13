#ifndef HP48XGCC_BINUTILS_SOURCE_LINE_HPP
#define HP48XGCC_BINUTILS_SOURCE_LINE_HPP

#include "str.hpp"

class SourceLine {
    static int a_ext(const Str &x);
    static int n_ext(const Str &x);

public:
    Str label;
    Str obc;
    int alp_ext = -1;
    int num_ext = -1;
    Str para;
    uint32_t binlen = 0;
    bool encoded = false;

    SourceLine(const Str &l, const Str &o, const Str &x, const Str &p)
        : label(l), obc(o), alp_ext(a_ext(x)), num_ext(n_ext(x)),
          para(p), binlen(0), encoded(false) {}

    SourceLine() = default;
};

#endif // HP48XGCC_BINUTILS_SOURCE_LINE_HPP
