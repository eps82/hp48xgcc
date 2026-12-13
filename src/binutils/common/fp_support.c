/* Floating-point formatting routines for HP48/HP49 BCD reals.
 * Original code (C) Alex Ramos 1993, ANSI-fied by Lutz Vieweg 1994.
 * Modernized to ISO C17 for 64-bit Windows/Linux.
 */

#include "fp_support.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *DtoER(double v) {
    static char buf[200];
    snprintf(buf, sizeof(buf), "%0.14E", v);
    return parse_ereal(buf);
}

char *DtoR(double v) {
    static char buf[200];
    snprintf(buf, sizeof(buf), "%0.11E", v);
    return parse_real(buf);
}

static char *chrtostr(int c) {
    static char buf[2];
    buf[0] = (char)c;
    buf[1] = '\0';
    return buf;
}

static char *reverse_str(const char *s) {
    static char buf[200];
    size_t l = strlen(s);
    if (l >= sizeof(buf)) {
        l = sizeof(buf) - 1;
    }
    buf[l] = '\0';
    for (size_t i = 0; i < l; ++i) {
        buf[l - 1 - i] = s[i];
    }
    return buf;
}

char *parse_ereal(const char *s) {
    return parse_float(s, 15, 5); /* HP48/49 extended real */
}

char *parse_real(const char *s) {
    return parse_float(s, 12, 3); /* HP48/49 standard 64-bit BCD real */
}

char *parse_float(const char *s, int size_mantissa, int size_exponent) {
    enum { INVALID_EXP = -7 };

    char mant[100];
    long exp_exp = 0;
    int imp_exp = INVALID_EXP;
    int sign = 1;
    int exp_sign = 1;
    int lz_exp = 0;
    int ptr = -1;
    int exparse = 0;
    int nonzero = 0;

    mant[0] = '\0';

    while (s[++ptr] != '\0') {
        switch (s[ptr]) {
        case 'E':
        case 'e':
            if (exparse) {
                return NULL;
            }
            exparse = 1;
            if (imp_exp == INVALID_EXP) {
                imp_exp = ptr - 1;
            }
            break;

        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
            nonzero = 1;
            /* fallthrough */
        case '0':
            if (exparse) {
                exp_exp = exp_exp * 10 + (s[ptr] - '0');
            } else if (s[ptr] != '0' || nonzero) {
                if ((int)strlen(mant) < size_mantissa) {
                    strcat(mant, chrtostr(s[ptr]));
                } else {
                    return NULL;
                }
            } else {
                --lz_exp;
            }
            break;

        case '-':
            if (exparse) {
                exp_sign = -1;
            } else {
                sign *= -1;
                ++s;
                --ptr;
            }
            break;

        case '+':
            ++s;
            --ptr;
            break;

        case '.':
            imp_exp = ptr - 1;
            break;

        default:
            return NULL;
        }
    }

    if (imp_exp == INVALID_EXP) {
        imp_exp = ptr - 1;
    }

    {
        static char out[100];
        char fmt[20];
        long e = (long)imp_exp + (long)exp_sign * exp_exp + (long)lz_exp;
        long pow10 = 1;
        for (int k = 0; k < size_exponent; ++k) {
            pow10 *= 10;
        }

        snprintf(fmt, sizeof(fmt), "%%0%dld", size_exponent);
        snprintf(out, sizeof(out), fmt, e >= 0 ? e : (pow10 + e));
        strcpy(out, reverse_str(out));

        size_t mant_len = strlen(mant);
        for (int i = size_mantissa - 1; i >= 0; --i) {
            strcat(out, chrtostr((size_t)i >= mant_len ? '0' : mant[i]));
        }
        strcat(out, chrtostr(sign == 1 ? '0' : '9'));
        return out;
    }
}
