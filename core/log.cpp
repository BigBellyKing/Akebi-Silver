#include "pch.h"

#include "core/log.h"

#include <fstream>

namespace core::log
{
    namespace
    {

        std::mutex g_mutex;
        std::ofstream g_file;
        HANDLE g_console = nullptr;

        constexpr std::string_view levelTag(Level level)
        {
            switch (level)
            {
            case Level::debug:
                return "DBG";
            case Level::info:
                return "INF";
            case Level::warning:
                return "WRN";
            case Level::error:
                return "ERR";
            }
            return "???";
        }

        constexpr WORD levelColor(Level level)
        {
            switch (level)
            {
            case Level::debug:
                return FOREGROUND_INTENSITY;
            case Level::info:
                return FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
            case Level::warning:
                return FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY;
            case Level::error:
                return FOREGROUND_RED | FOREGROUND_INTENSITY;
            }
            return 0;
        }

    } // namespace

    void initialize(const std::filesystem::path& file)
    {
        std::scoped_lock lock(g_mutex);
        g_file.open(file, std::ios::out | std::ios::trunc);
    }

    void shutdown()
    {
        setConsoleVisible(false);
        std::scoped_lock lock(g_mutex);
        g_file.close();
    }

    void setConsoleVisible(bool visible)
    {
        std::scoped_lock lock(g_mutex);
        if (visible == (g_console != nullptr)) return;

        if (visible)
        {
            if (!AllocConsole()) return;
            SetConsoleTitleW(L"Akebi Silver");
            SetConsoleOutputCP(CP_UTF8);
            g_console = GetStdHandle(STD_OUTPUT_HANDLE);
        }
        else
        {
            g_console = nullptr;
            FreeConsole();
        }
    }

    void write(Level level, std::string_view message)
    {
        SYSTEMTIME time{};
        GetLocalTime(&time);
        const std::string line = std::format("[{:02}:{:02}:{:02}.{:03}] [{}] {}\n",
                                             time.wHour,
                                             time.wMinute,
                                             time.wSecond,
                                             time.wMilliseconds,
                                             levelTag(level),
                                             message);

        OutputDebugStringA(line.c_str());

        std::scoped_lock lock(g_mutex);
        if (g_file.is_open()) g_file << line << std::flush;
        if (g_console)
        {
            SetConsoleTextAttribute(g_console, levelColor(level));
            WriteConsoleA(
                g_console, line.data(), static_cast<DWORD>(line.size()), nullptr, nullptr);
        }
    }

} // namespace core::log
