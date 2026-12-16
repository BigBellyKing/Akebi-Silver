#include "pch.h"

#include "cheat/features/player/body_state_hold.h"

#include "cheat/features/combat/battle.h"

namespace cheat::features
{
    namespace
    {

        constexpr SDK::ESPBodyStateChangeKey holdKey = SDK::ESPBodyStateChangeKey::NPCDebugSystem;
        // More than one, for holds left stacked on a character by an earlier build.
        constexpr int releaseCalls = 3;
        constexpr int loggedCalls = 12;

        const SDK::FSPSCharacterStatesComponent*
        statesOf(const SDK::ASPGameCharacterBase& character)
        {
            static const bool present = battle::has<SDK::ASPGameCharacterBase>(
                "SPGameCharacterBase", "GetSPStructComponentContainer");
            static const SDK::UScriptStruct* type = nullptr;

            const SDK::USPStructComponentContainer* container =
                present ? character.GetSPStructComponentContainer() : nullptr;
            if (!container) return nullptr;
            for (const SDK::FInstancedStruct& component : container->RuntimeComponents)
            {
                if (!component.ScriptStruct || !component.StructMemory) continue;
                if (!type && component.ScriptStruct->GetName() == "SPSCharacterStatesComponent")
                    type = component.ScriptStruct;
                if (component.ScriptStruct == type)
                    return reinterpret_cast<const SDK::FSPSCharacterStatesComponent*>(
                        component.StructMemory);
            }
            return nullptr;
        }

    } // namespace

    BodyStateHold::BodyStateHold(std::string name, SDK::ECharacterBodyState state, Setter setter)
        : m_name(std::move(name))
        , m_state(state)
        , m_setter(setter)
    {
    }

    void BodyStateHold::sync(bool held)
    {
        SDK::ASPGameCharacterBase* character = battle::fieldedCharacter();
        if (!character) return;
        const std::optional<int> count = holds(*character);
        // The count is trusted only once a hold has shown up in it.
        if (count && *count > 0) m_counted = true;
        if (m_counted && (!count || (*count > 0) == held)) return;

        const SDK::USPRoleManagerSystem* roleManager = battle::roleManager();
        const Moment now{.character = character,
                         .inFight = roleManager && roleManager->IsInFight(),
                         .held = held};
        if (now == m_unanswered || (!m_counted && !held && !m_unanswered.character)) return;
        set(*character, held, count);
        m_unanswered = holds(*character) == count ? now : Moment{};
    }

    void BodyStateHold::releaseFielded()
    {
        for (int call = 0; call < releaseCalls; ++call)
            sync(false);
    }

    std::optional<int> BodyStateHold::holds(const SDK::ASPGameCharacterBase& character) const
    {
        const SDK::FSPSCharacterStatesComponent* states = statesOf(character);
        if (!states) return std::nullopt;
        for (const auto& state : states->BodyStateMap)
        {
            if (state.Key() != m_state) continue;
            for (const auto& source : state.Value().BodyStateChangeByKey)
                if (source.Key() == holdKey) return source.Value();
        }
        return 0;
    }

    void BodyStateHold::set(SDK::ASPGameCharacterBase& character, bool held,
                            std::optional<int> before)
    {
        SDK::USPNPCDebugSystem* system = battle::debugSystem();
        if (!system) return;
        (system->*m_setter)(held);
        if (m_logged >= loggedCalls) return;
        ++m_logged;

        std::string others;
        for (const SDK::ASPGameCharacterBase* member : battle::party())
            if (member != &character)
                others +=
                    std::format(", {} holds {}", member->GetName(), holds(*member).value_or(-1));
        LOG_INFO("{}: {} on {}, holds {} -> {}{}",
                 m_name,
                 held ? "taken" : "given back",
                 character.GetName(),
                 before.value_or(-1),
                 holds(character).value_or(-1),
                 others);
    }

} // namespace cheat::features
