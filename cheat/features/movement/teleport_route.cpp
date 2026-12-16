#include "pch.h"

#include "cheat/features/movement/teleport_route.h"

#include "cheat/features/register.h"
#include "core/ui/notify.h"

#include <fonts/IconsFontAwesome6.h>

namespace cheat::features
{

    TeleportRoute::TeleportRoute(Teleport& teleport)
        : Feature({
              .id = "teleport_route",
              .name = "Teleport Route",
              .section = sections::teleport,
              .configSection = sections::movement,
              .description =
                  "Visit saved stops in order. Combat pauses the route. Editing stops ends it.",
          })
        , m_teleport(teleport)
    {
    }

    void TeleportRoute::drawMenu()
    {
        core::ui::sliderFloat("Wait at each stop", m_wait, 1.0f, 60.0f, "%.0f s");
        core::ui::toggle("Loop", m_loop);
        if (core::ui::actionButton(ICON_FA_FORWARD_STEP "  Next stop", m_nextKey)) postStep(1);
        if (core::ui::actionButton(ICON_FA_BACKWARD_STEP "  Previous stop", m_previousKey))
            postStep(-1);
    }

    void TeleportRoute::onEnable()
    {
        m_profile = core::config::activeProfile();
        m_stops = m_teleport.stopsOnCurrentMap();
        m_stop = -1;
        m_leaveAt = {};
        m_travelling = false;
    }

    void TeleportRoute::onTick(float)
    {
        if (core::config::changedOnDisk())
        {
            setEnabled(false);
            return;
        }
        if (m_teleport.isTravelling())
        {
            m_travelling = true;
            return;
        }
        const auto now = Clock::now();
        if (std::exchange(m_travelling, false))
            m_leaveAt =
                now + std::chrono::duration_cast<Clock::duration>(
                          std::chrono::duration<float>(std::clamp(m_wait.get(), 1.0f, 60.0f)));
        if (now < m_leaveAt) return;

        auto* roleManager = sdk::getSystem<SDK::USPRoleManagerSystem>();
        if (!roleManager || roleManager->IsInFight()) return;
        if (!step(1)) setEnabled(false);
    }

    void TeleportRoute::postStep(int direction)
    {
        core::features::post([this, direction] { step(direction); });
    }

    bool TeleportRoute::step(int direction)
    {
        if (m_teleport.isTravelling()) return true;
        if (core::config::changedOnDisk()) return false;
        const auto profile = core::config::activeProfile();
        const auto stops = m_teleport.stopsOnCurrentMap();
        if (m_profile != profile || m_stops != stops)
        {
            m_stop = -1;
            m_profile = profile;
            m_stops = stops;
            if (isEnabled())
            {
                core::ui::notify::push(core::ui::notify::Type::warning,
                                       "Route changed. Start again to use the new stops.");
                setEnabled(false);
                return false;
            }
        }
        const auto count = static_cast<std::ptrdiff_t>(stops.size());
        if (count == 0)
        {
            core::ui::notify::push(core::ui::notify::Type::warning,
                                   "Teleport Route: no saved positions on this map");
            return false;
        }

        std::ptrdiff_t next = m_stop < 0 && direction < 0 ? count - 1 : m_stop + direction;
        if (next >= count || next < 0)
        {
            if (!m_loop)
            {
                core::ui::notify::push(core::ui::notify::Type::info,
                                       "Teleport Route: end of the route");
                return false;
            }
            next = next < 0 ? count - 1 : 0;
        }
        m_stop = next;

        const SavedPosition& stop = stops[static_cast<std::size_t>(next)];
        m_teleport.teleportTo({stop.location[0], stop.location[1], stop.location[2]}, stop.name);
        return true;
    }

} // namespace cheat::features
