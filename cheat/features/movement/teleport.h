#pragma once

#include <nlohmann/json.hpp>

#include <array>
#include <atomic>
#include <optional>

namespace cheat::features
{

    struct SavedPosition
    {
        std::string name;
        std::int64_t mapId = 0;
        std::array<double, 3> location{};
        std::array<double, 4> rotation{0.0, 0.0, 0.0, 1.0};

        bool operator==(const SavedPosition&) const = default;
    };
    void to_json(nlohmann::json& json, const SavedPosition& position);
    void from_json(const nlohmann::json& json, SavedPosition& position);

    // Same map only. Moves the character the way No Clip does and holds it at the target until
    // World Partition has streamed the area in.
    class Teleport final : public core::Feature
    {
        public:
        Teleport();

        void drawMenu() override;
        void onTick(float deltaSeconds) override;

        // Game thread. A feet location on the current map.
        void teleportTo(const SDK::FVector& location, std::string name);
        // Game thread. The saved positions of the current map, in list order.
        std::vector<SavedPosition> stopsOnCurrentMap() const;
        bool isTravelling() const
        {
            return m_pending.has_value();
        }

        private:
        void saveCurrent(std::string name);
        void edit(std::size_t index, const SavedPosition& expected, int direction);
        std::atomic<std::int64_t> m_map{0};
        std::string m_profile;
        bool m_allMaps = false;
        std::optional<SavedPosition> m_selected;
        std::string m_rename;
        void request(SavedPosition target);

        core::Field<std::vector<SavedPosition>> m_positions{configPath("positions"), {}};

        std::string m_nameInput;
        std::string m_filter;
        std::array<double, 3> m_coordinates{};
        std::atomic<bool> m_hasUndo{false};

        // Game thread only.
        std::optional<SavedPosition> m_pending;
        std::optional<SavedPosition> m_undo;
        float m_pendingSeconds = 0.0f;
        float m_heldSeconds = 0.0f;
        bool m_dismountRequested = false;
        bool m_moved = false;
    };

} // namespace cheat::features
