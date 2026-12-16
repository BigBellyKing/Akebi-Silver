#include "pch.h"

#include "cheat/features/movement/mount.h"

#include <cppsdk/SDK/MainGame_classes.hpp>
#include <cmath>

namespace cheat::features::mount
{
    SDK::ASPGameCharacterBase* currentHorse()
    {
        auto* roles = sdk::getSystem<SDK::USPRoleManagerSystem>();
        if (!roles || !roles->Vr_IsRidingState() ||
            roles->Vr_GetRidingTransitionState() != SDK::ERidingTransitionState::Idle)
            return nullptr;

        auto* horse = roles->GetHorseActor();
        if (!horse || horse->IsDefaultObject() || horse->IsA(SDK::ASPRaceCharacter::StaticName()))
            return nullptr;
        if (SDK::USPHorseRaceGamePlaySystem::StaticClass())
        {
            if (auto* race = sdk::getSystem<SDK::USPHorseRaceGamePlaySystem>();
                race && (race->bLoading || race->CurState != SDK::ESPHorseRaceState::None))
                return nullptr;
        }
        return horse;
    }

    SDK::UHorseRidingGameplayComp* gameplay(SDK::ASPGameCharacterBase* horse)
    {
        if (auto* comp = sdk::findComponent<SDK::UHorseRidingGameplayComp>(horse)) return comp;
        auto* special = sdk::findComponent<SDK::USPHorseSpecialMoveComponent>(horse);
        return special ? special->HorseGameplay : nullptr;
    }

    void ScaledValue::apply(float& value, float factor)
    {
        if (factor == 1.0f) return restore(value);
        if (!m_active || value != m_written)
        {
            m_active = false;
            if (!std::isfinite(value) || value <= 0.0f) return;
            m_original = value;
        }
        const float next = m_original * factor;
        if (!std::isfinite(next) || next < 0.0f) return;
        if (value != next) value = next;
        m_written = next;
        m_active = true;
    }

    void ScaledValue::restore(float& value)
    {
        if (m_active && value == m_written) value = m_original;
        m_active = false;
    }
} // namespace cheat::features::mount
