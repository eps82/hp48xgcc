#ifndef HP48XGCC_BINUTILS_FP_SUPPORT_H
#define HP48XGCC_BINUTILS_FP_SUPPORT_H

#ifdef __cplusplus
extern "C" {
#endif

char *parse_ereal(const char *s);
char *parse_real(const char *s);
char *parse_float(const char *s, int size_mantissa, int size_exponent);
char *DtoER(double v);
char *DtoR(double v);

#ifdef __cplusplus
}
#endif

#endif /* HP48XGCC_BINUTILS_FP_SUPPORT_H */
