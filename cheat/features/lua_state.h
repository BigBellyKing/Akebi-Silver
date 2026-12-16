#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

namespace cheat::features
{

    // Finds the game's Lua state once, in the background, for every feature that reads Lua. The
    // features hold it, so the search thread is joined when they are destroyed on unload.
    class LuaState
    {
        public:
        enum class Status : std::uint8_t
        {
            idle,
            searching,
            found,
            failed,
        };

        static std::shared_ptr<LuaState> shared();

        // Game thread: starts the search on the first call.
        void request();
        Status status() const
        {
            return m_status;
        }
        // The global_State, or 0 until found.
        std::uintptr_t get() const
        {
            return m_state;
        }

        private:
        std::atomic<Status> m_status{Status::idle};
        std::atomic<std::uintptr_t> m_state{0};

        // Declared last so it is joined before the state it publishes to is destroyed.
        std::jthread m_worker;
    };

} // namespace cheat::features
