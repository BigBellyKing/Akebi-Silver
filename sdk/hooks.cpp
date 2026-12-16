#include "pch.h"

#include "sdk/hooks.h"

#include "core/log.h"
#include "core/memory/hook.h"
#include "sdk/globals.h"

namespace sdk::hooks
{
    namespace
    {

        using ProcessEventFn = void (*)(SDK::UObject*, SDK::UFunction*, void*);

        struct Callbacks
        {
            std::vector<std::pair<Handle, PreCallback>> pre;
            std::vector<std::pair<Handle, PostCallback>> post;
        };

        ProcessEventFn g_processEvent = nullptr;
        DWORD g_gameThread = 0;

        std::unordered_map<SDK::UFunction*, Callbacks> g_callbacks;
        Handle g_nextHandle = 1;

        void requireGameThread()
        {
            if (GetCurrentThreadId() != g_gameThread)
                throw std::logic_error(
                    "sdk::hooks callbacks can only be changed on the game thread");
        }

        void processEventDetour(SDK::UObject* object, SDK::UFunction* function, void* params);

        // The first caller is on the game thread by contract.
        void requireHook(const SDK::UFunction* function)
        {
            if (!function) throw std::runtime_error("The game function to hook was not found");
            if (g_processEvent)
            {
                requireGameThread();
                return;
            }
            g_gameThread = GetCurrentThreadId();
            void* target = globals::processEvent();
            if (!target || !core::hook::initialize() ||
                !core::hook::create(target, &processEventDetour, g_processEvent))
                throw std::runtime_error("ProcessEvent could not be hooked");
            LOG_INFO("ProcessEvent hooked, game thread {}", g_gameThread);
        }

        template <class Fn>
        void runCallback(SDK::UFunction* function, Fn&& fn)
        {
            try
            {
                fn();
            }
            catch (const std::exception& e)
            {
                LOG_ERROR("ProcessEvent callback for {} failed: {}", function->GetName(), e.what());
            }
        }

        void processEventDetour(SDK::UObject* object, SDK::UFunction* function, void* params)
        {
            core::hook::InFlight inFlight;
            if (GetCurrentThreadId() != g_gameThread)
            {
                g_processEvent(object, function, params);
                return;
            }

            const auto it = g_callbacks.find(function);
            if (it == g_callbacks.end())
            {
                g_processEvent(object, function, params);
                return;
            }

            // Copied because a callback may remove itself.
            const Callbacks callbacks = it->second;
            bool callOriginal = true;
            for (const auto& [handle, callback] : callbacks.pre)
                runCallback(function, [&] { callOriginal &= callback(object, params); });
            if (callOriginal) g_processEvent(object, function, params);
            for (const auto& [handle, callback] : callbacks.post)
                runCallback(function, [&] { callback(object, params); });
        }

    } // namespace

    Handle addPre(SDK::UFunction* function, PreCallback callback)
    {
        requireHook(function);
        const Handle handle = g_nextHandle++;
        g_callbacks[function].pre.emplace_back(handle, std::move(callback));
        return handle;
    }

    Handle addPost(SDK::UFunction* function, PostCallback callback)
    {
        requireHook(function);
        const Handle handle = g_nextHandle++;
        g_callbacks[function].post.emplace_back(handle, std::move(callback));
        return handle;
    }

    void remove(Handle handle)
    {
        requireGameThread();
        for (auto it = g_callbacks.begin(); it != g_callbacks.end();)
        {
            std::erase_if(it->second.pre, [&](const auto& entry) { return entry.first == handle; });
            std::erase_if(it->second.post,
                          [&](const auto& entry) { return entry.first == handle; });
            it = it->second.pre.empty() && it->second.post.empty() ? g_callbacks.erase(it)
                                                                   : std::next(it);
        }
    }

} // namespace sdk::hooks
