#pragma once

#include <filesystem>
#include <format>
#include <string_view>

namespace core::log
{

    enum class Level
    {
        debug,
        info,
        warning,
        error
    };

    void initialize(const std::filesystem::path& file);
    void shutdown();
    void setConsoleVisible(bool visible);
    void write(Level level, std::string_view message);

    template <class... Args>
    void print(Level level, std::format_string<Args...> format, Args&&... args)
    {
        write(level, std::format(format, std::forward<Args>(args)...));
    }

} // namespace core::log

#define LOG_DEBUG(...) ::core::log::print(::core::log::Level::debug, __VA_ARGS__)
#define LOG_INFO(...) ::core::log::print(::core::log::Level::info, __VA_ARGS__)
#define LOG_WARNING(...) ::core::log::print(::core::log::Level::warning, __VA_ARGS__)
#define LOG_ERROR(...) ::core::log::print(::core::log::Level::error, __VA_ARGS__)
