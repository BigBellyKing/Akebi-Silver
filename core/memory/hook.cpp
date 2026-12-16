#include "pch.h"

#include "core/memory/hook.h"

#include "core/log.h"

#include <MinHook.h>
#include <thread>

namespace core::hook
{

    bool initialize()
    {
        const MH_STATUS status = MH_Initialize();
        if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED)
        {
            LOG_ERROR("MH_Initialize failed: {}", MH_StatusToString(status));
            return false;
        }
        return true;
    }

    void disableAll()
    {
        MH_DisableHook(MH_ALL_HOOKS);
    }

    void uninitialize()
    {
        MH_Uninitialize();
    }

    bool createRaw(void* target, void* detour, void** original)
    {
        MH_STATUS status = MH_CreateHook(target, detour, original);
        if (status == MH_OK) status = MH_EnableHook(target);
        if (status != MH_OK)
        {
            LOG_ERROR("Hook at {} failed: {}", target, MH_StatusToString(status));
            return false;
        }
        return true;
    }

    bool InFlight::waitIdle(std::chrono::milliseconds timeout)
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (s_count.load(std::memory_order_acquire) != 0)
        {
            if (std::chrono::steady_clock::now() >= deadline) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return true;
    }

} // namespace core::hook
