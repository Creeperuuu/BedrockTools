#pragma once

#include <fmt/format.h>
#include <string>
#include <string_view>

namespace pl::log {

// Thin wrapper over the LeviLamina io logger; keeps the preloader call sites
// (Logger::getOrCreate(...).error(...)) compiling on PC.
class Logger {
public:
    static Logger& getOrCreate(std::string_view name);

    template <typename... Args>
    void info(fmt::format_string<Args...> format, Args&&... args) {
        write("info", fmt::format(format, std::forward<Args>(args)...));
    }
    template <typename... Args>
    void warn(fmt::format_string<Args...> format, Args&&... args) {
        write("warn", fmt::format(format, std::forward<Args>(args)...));
    }
    template <typename... Args>
    void error(fmt::format_string<Args...> format, Args&&... args) {
        write("error", fmt::format(format, std::forward<Args>(args)...));
    }
private:
    void write(const char* level, std::string_view message);

    std::string mName;
};

} // namespace pl::log
