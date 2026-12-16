#include "pch.h"

#include "cheat/features/lua_state.h"

#include "sdk/lua.h"

#include <cppsdk/SDK/UnLua_classes.hpp>

namespace cheat::features
{

    std::shared_ptr<LuaState> LuaState::shared()
    {
        static std::mutex mutex;
        static std::weak_ptr<LuaState> instance;
        std::scoped_lock lock(mutex);
        std::shared_ptr<LuaState> state = instance.lock();
        if (!state)
        {
            state = std::make_shared<LuaState>();
            instance = state;
        }
        return state;
    }

    void LuaState::request()
    {
        if (m_status != Status::idle) return;
        m_status = Status::searching;

        // Collected here because walking GObjects is only safe on the game thread.
        std::vector<std::uintptr_t> roots;
        const auto addRoot = [&](const SDK::UObject& object)
        { roots.push_back(reinterpret_cast<std::uintptr_t>(&object)); };
        sdk::forEachInstance<SDK::ULuaEnvLocator>(addRoot);
        sdk::forEachInstance<SDK::UUnLuaManager>(addRoot);

        m_worker = std::jthread(
            [this, roots = std::move(roots)](std::stop_token stop)
            {
                std::uintptr_t state = sdk::lua::findGlobalStateFrom(roots);
                if (state)
                {
                    LOG_INFO("Lua state 0x{:X} found from {} UnLua objects", state, roots.size());
                }
                else
                {
                    LOG_INFO("Lua state not reachable from UnLua objects, scanning memory");
                    state = sdk::lua::scanForGlobalState(stop);
                    if (state) LOG_INFO("Lua state 0x{:X} found by memory scan", state);
                }
                if (stop.stop_requested()) return;
                if (!state) LOG_WARNING("Lua state not found");
                m_state = state;
                m_status = state ? Status::found : Status::failed;
            });
    }

} // namespace cheat::features
