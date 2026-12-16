#pragma once

#include <vector>

namespace cheat::features
{

    // Skills are gated by weapon ammo depots, so the current character's depots are refilled
    // through the game's own charge function in a fight.
    class NoSkillCooldown final : public core::Feature
    {
        public:
        NoSkillCooldown();

        void onTick(float deltaSeconds) override;

        private:
        // Game thread.
        std::vector<std::int32_t> m_depotIds;
        const SDK::AActor* m_character = nullptr;
        float m_sinceCharge = 0.0f;
        float m_sinceScan = 0.0f;
    };

} // namespace cheat::features
