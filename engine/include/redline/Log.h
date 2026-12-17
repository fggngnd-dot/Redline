#pragma once
#include <cstdio>
#include <string_view>

namespace redline::log {

inline void info(std::string_view msg) { std::fprintf(stdout, "[redline] %.*s\n", int(msg.size()), msg.data()); std::fflush(stdout); }
inline void warn(std::string_view msg) { std::fprintf(stderr, "[redline] warning: %.*s\n", int(msg.size()), msg.data()); }
inline void error(std::string_view msg) { std::fprintf(stderr, "[redline] ERROR: %.*s\n", int(msg.size()), msg.data()); }

} // namespace redline::log
