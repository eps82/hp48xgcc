#include "compat_error.hpp"
#include "str.hpp"

#include <iostream>
#include <vector>

namespace {
std::vector<std::string> g_errors;
}

namespace hp48 {

void set_error(const std::string &context, const std::string &message) {
    g_errors.clear();
    g_errors.push_back(context + message);
}

void add_error(const std::string &context, const std::string &message) {
    g_errors.push_back(context + message);
}

std::string get_error() {
    std::string out;
    for (const auto &entry : g_errors) {
        out += entry;
        out += '\n';
    }
    return out;
}

void disp_error() {
    for (const auto &entry : g_errors) {
        std::cerr << entry << '\n';
    }
    g_errors.clear();
}

void clear_error() {
    g_errors.clear();
}

} // namespace hp48

void set_error(const Str &context, const Str &message) {
    hp48::set_error(context.std_str(), message.std_str());
}

void add_error(const Str &context, const Str &message) {
    hp48::add_error(context.std_str(), message.std_str());
}

std::string get_error() {
    return hp48::get_error();
}

void disp_error() {
    hp48::disp_error();
}
