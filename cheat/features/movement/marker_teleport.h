#pragma once

#include "cheat/features/movement/teleport.h"

#include <mutex>

namespace cheat::features
{

    // On-screen world markers are children of TrackBox widgets; each slot holds the marker's
    // world position. Assumes the tracked quest uses this marker style.
    class MarkerTeleport final : public core::Feature
    {
        public:
        explicit MarkerTeleport(Teleport& teleport);

        void drawMenu() override;

        private:
        struct Marker
        {
            std::string type;
            SDK::FVector location;
            double meters = 0.0;
        };

        void refresh();
        void goToQuest();
        void goTo(const Marker& marker);

        Teleport& m_teleport;
        core::HotkeyField m_questKey{configPath("quest_key"), {}, [this] { goToQuest(); }};

        std::mutex m_mutex;
        std::vector<Marker> m_markers;
    };

} // namespace cheat::features
