#pragma once

#include <chrono>

namespace cheat::features
{

    class EnemyVacuum final : public core::Feature
    {
        public:
        EnemyVacuum();

        void drawMenu() override;
        std::string statusText() const override;

        void onTick(float deltaSeconds) override;
        void onDisable() override;

        private:
        struct Placed
        {
            sdk::WeakObject<SDK::AActor> actor;
            SDK::FVector location;
        };

        void logDrift(SDK::AActor* actor, const SDK::FVector& location);

        core::Field<float> m_range{configPath("range"), 30.0f};
        core::Field<float> m_distance{configPath("distance"), 3.0f};
        core::Field<bool> m_bosses{configPath("bosses"), false};

        // Game thread.
        std::vector<Placed> m_placed;
        std::chrono::steady_clock::time_point m_nextPull;
        int m_logged = 0;
    };

} // namespace cheat::features
