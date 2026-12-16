#pragma once

#include "cheat/features/visual/esp_names.h"

#include <array>
#include <atomic>
#include <memory>
#include <optional>
#include <unordered_set>

namespace cheat::features
{

    class Teleport;

    // Teleports to the nearest chest or collectable spawn point on the map.
    // The spawn table has no collected state, so visited points and opened objects are skipped.
    class LootTeleport final : public core::Feature
    {
        public:
        explicit LootTeleport(Teleport& teleport);

        void drawMenu() override;
        void onTick(float deltaSeconds) override;

        private:
        struct Target
        {
            const char* label;
            esp::ObjectCategory category;
            core::HotkeyField key;
        };

        void request(esp::ObjectCategory category);
        void teleportToNearest(esp::ObjectCategory category, const esp::Names& names,
                               const SDK::FVector& player);
        void skipCollected(const esp::Names& names);

        Teleport& m_teleport;
        std::shared_ptr<esp::NameLoader> m_names = esp::NameLoader::shared();

        std::array<Target, 5> m_targets;
        std::atomic<std::size_t> m_visitedCount{0};

        // Game thread.
        std::optional<esp::ObjectCategory> m_pending;
        std::unordered_set<std::int64_t> m_visited;
        std::int64_t m_loggedMap = 0;
    };

} // namespace cheat::features
