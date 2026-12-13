#ifndef HP48XGCC_BINUTILS_COMPAT_ERROR_HPP
#define HP48XGCC_BINUTILS_COMPAT_ERROR_HPP

#include <string>

class Str;

namespace hp48 {

void set_error(const std::string &context, const std::string &message);
void add_error(const std::string &context, const std::string &message);
std::string get_error();
void disp_error();
void clear_error();

} // namespace hp48

// Compatibility wrappers matching legacy call sites in class/clld
void set_error(const Str &context, const Str &message);
void add_error(const Str &context, const Str &message);
std::string get_error();
void disp_error();

#endif // HP48XGCC_BINUTILS_COMPAT_ERROR_HPP
