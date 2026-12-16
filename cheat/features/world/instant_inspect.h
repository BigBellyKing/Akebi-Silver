#pragma once

#include "cheat/features/lua_state.h"

namespace cheat::features
{

    // Observing a pedestrian runs in the Lua Expose system. Its timers are shortened and the game
    // advances to the requested target progress. Lowering MaxObserveProgress leaves it stuck.
    class InstantInspect final : public core::Feature
    {
        public:
        InstantInspect();

        void onTick(float deltaSeconds) override;
        void onDisable() override;

        private:
        struct Override
        {
            std::string key;
            double original = 0.0;
            double written = 0.0;
        };

        bool findSystem();
        void setOverride(std::string key, double written);
        void applyOverrides();
        void restore();
        void completeObservation();
        void logReady(std::int64_t target);

        std::shared_ptr<LuaState> m_lua = LuaState::shared();

        // Game thread.
        std::uintptr_t m_system = 0;
        std::vector<Override> m_overrides;
        std::int64_t m_observed = -1;
        std::chrono::steady_clock::time_point m_observedAt;
        bool m_ready = false;
        int m_described = 0;
        int m_fillsLogged = 0;
        float m_sinceCheck = 0.0f;
        float m_sinceSearch = 0.0f;
        bool m_searched = false;
        bool m_reported = false;
    };

} // namespace cheat::features
