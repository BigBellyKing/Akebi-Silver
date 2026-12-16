#pragma once

#include "cheat/features/combat/battle.h"

#include <chrono>

namespace cheat::features
{

    class KillAura final : public core::Feature
    {
        public:
        KillAura();

        void drawMenu() override;
        std::string statusText() const override;

        void onTick(float deltaSeconds) override;
        void onDisable() override;

        private:
        struct Struck
        {
            sdk::WeakObject<SDK::AActor> actor;
            int hits = 0;
        };

        void kill(const std::vector<battle::Monster>& targets, const SDK::FVector& origin);
        void stun(const std::vector<battle::Monster>& targets, const SDK::FVector& origin);
        void weaken(SDK::USPBluePrintComponentBase& attributes, const battle::Monster& boss);
        void hitAll(bool stunning, const std::vector<battle::Monster>& targets,
                    const SDK::FVector& origin);
        int countHit(SDK::AActor* actor);
        bool mayLog();

        core::Field<int> m_mode{configPath("mode"), 0};
        core::Field<float> m_radius{configPath("radius"), 10.0f};
        core::Field<bool> m_bosses{configPath("bosses"), false};
        core::Field<bool> m_hitAll{configPath("hit_all"), true};

        // Game thread.
        std::vector<Struck> m_struck;
        std::chrono::steady_clock::time_point m_nextPulse;
        std::chrono::steady_clock::time_point m_nextHitAll;
        bool m_drain = false;
        bool m_blockedByBoss = false;
        int m_logged = 0;
    };

} // namespace cheat::features
