#include "pch.h"

#include "cheat/main.h"

#include "cheat/features/register.h"
#include "core/core.h"
#include "core/crash.h"
#include "core/ui/notify.h"

namespace cheat
{
    namespace
    {

        std::filesystem::path moduleDirectory(HMODULE module)
        {
            std::wstring path(MAX_PATH, L'\0');
            path.resize(GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size())));
            return std::filesystem::path(path).parent_path();
        }

    } // namespace

    DWORD WINAPI run(LPVOID parameter)
    {
        const auto module = static_cast<HMODULE>(parameter);
        std::filesystem::path directory = moduleDirectory(module);
        const bool mapped = directory.empty();
        if (mapped) directory = moduleDirectory(nullptr);

        core::log::initialize(directory / "akebi-silver.log");
        core::log::setConsoleVisible(true);
        core::crash::install();
        LOG_INFO("Injected, files in {}", directory.string());
        if (mapped)
            LOG_WARNING(
                "Module is not in the loader list (manually mapped?); unload cannot free it");

        const HWND window = core::waitForWindow(L"UnrealWindow");
        const bool sdkReady = sdk::initialize();

        if (core::initialize(
                {.window = window, .directory = directory, .registerFeatures = &registerFeatures}))
        {
            if (sdkReady)
                core::startGameTick();
            else
                core::ui::notify::push(
                    core::ui::notify::Type::error,
                    "SDK offsets do not match this game build; game features will not run.");
            core::waitForUnloadRequest();
        }

        const bool canUnload = core::shutdown();
        core::crash::uninstall();
        core::log::shutdown();
        if (canUnload) FreeLibraryAndExitThread(module, 0);
        return 0;
    }

} // namespace cheat
