#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../protect/oxorany.hpp"
#include "../version.hpp"

namespace {

bool color_enabled() {
    const char* no_color = std::getenv("NO_COLOR");
    const char* al_no_color = std::getenv("AL_NO_COLOR");
    return (!no_color || !*no_color) &&
           (!al_no_color || std::strcmp(al_no_color, "1") != 0);
}

// VISION console artwork (red on supported ANSI terminals).
constexpr const char kVisionAscii[] = R"VISION(
 :::        .: .:.:.     ::::::    :::           :::        :::
 :::       .::::::::.   ::::::::   :::   .:::::.  :::::    :::::
 ,,,       ,,,,  ,,,,,,,, ,,,     .,,,,,,,.  ,,,,,,,     ,,,
 \[[   .[[/   [[[ '[==/[[[[,[[[,[[      \[[,[[[[[.   '[[
  Y$c.$$"    $$$   '''     $$$$$$$,        $$$$$$   "Y$c$$
   Y88P      888  88b     dP888"888 ,_ _,88P888    Y88
    MP       MMM "YMmMY" MMM "YMMMMMP" MMM       YM
)VISION";

} // namespace

void al_print_native_banner() {
    const bool color = color_enabled();
    if (color) std::fputs("\033[1;38;2;228;24;39m", stdout);
    std::fputs(kVisionAscii, stdout);
    if (color) std::fputs("\033[0m", stdout);
    std::fputs("\n", stdout);
    if (color) std::fputs("\033[1;32m[+]\033[1;37m ", stdout);
    else std::fputs("[+] ", stdout);
    std::fputs(oxorany("VISION " AL_RELEASE_VERSION " | arm64-v8a"), stdout);
    std::fputs(color ? "\033[0m\n" : "\n", stdout);
    std::fflush(stdout);
}
