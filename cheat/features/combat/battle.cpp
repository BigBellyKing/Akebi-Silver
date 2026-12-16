#include "pch.h"

#include "cheat/features/combat/battle.h"

#include <cmath>
#include <unordered_map>

namespace cheat::features::battle
{
    namespace
    {

        using Attribute = SDK::ESPAttributeType;
        using Script = SDK::USPBluePrintComponentBase;
        using Clock = std::chrono::steady_clock;

        constexpr std::chrono::seconds scriptScanInterval{3};
        // Walks every object, so it runs less often than the look at the party.
        constexpr std::chrono::seconds scriptFullScanInterval{12};
        constexpr std::chrono::seconds trustRetryInterval{10};
        constexpr int diagnosticLimit = 6;
        constexpr int unknownMonsterLogLimit = 8;

        struct Kind
        {
            SDK::ESP_MonsterType type = SDK::ESP_MonsterType::None;
            bool immovable = false;
        };

        bool isTemplate(const SDK::UObject& object)
        {
            return object.IsDefaultObject() ||
                   (static_cast<std::uint32_t>(object.Flags) &
                    static_cast<std::uint32_t>(SDK::EObjectFlags::ArchetypeObject)) != 0;
        }

        bool scriptFunctionsPresent()
        {
            static const bool present =
                has<SDK::UActorComponent>("ActorComponent", "GetOwner") &&
                has<Script>("SPBluePrintComponentBase", "GetAttributeValue") &&
                has<Script>("SPBluePrintComponentBase", "AddAttributeValue") &&
                has<Script>("SPBluePrintComponentBase", "ApplyAttack") &&
                has<Script>("SPBluePrintComponentBase", "GetLifeState") &&
                has<Script>("SPBluePrintComponentBase", "IsInStunState");
            return present;
        }

        // Class defaults and Blueprint templates carry these components too and belong to no
        // world.
        SDK::AActor* liveOwner(Script* script)
        {
            if (!script || isTemplate(*script)) return nullptr;
            SDK::AActor* owner = script->GetOwner();
            return owner && !isTemplate(*owner) ? owner : nullptr;
        }

        Script* findScript(bool everywhere)
        {
            const std::vector<SDK::ASPGameCharacterBase*> members = party();
            for (SDK::ASPGameCharacterBase* member : members)
            {
                Script* script = sdk::findComponent<Script>(member);
                if (liveOwner(script)) return script;
            }
            if (!everywhere) return nullptr;

            Script* found = nullptr;
            bool foundInParty = false;
            sdk::forEachInstance<Script>(
                [&](Script& candidate)
                {
                    if (foundInParty) return;
                    const SDK::AActor* owner = liveOwner(&candidate);
                    if (!owner) return;
                    foundInParty = std::ranges::any_of(members,
                                                       [&](const SDK::ASPGameCharacterBase* member)
                                                       { return member == owner; });
                    if (!found || foundInParty) found = &candidate;
                });
            return found;
        }

        // The script interface takes plain integers. They are taken to be ESPAttributeType
        // values only when what it reads on the fielded character agrees with the typed read.
        bool attributeIdsMatch(Script& script, SDK::ASPGameCharacterBase& character)
        {
            const double scriptMaxHealth =
                script.GetAttributeValue(&character, attributeId(Attribute::MAXHP));
            const double scriptHealth =
                script.GetAttributeValue(&character, attributeId(Attribute::HP));
            const double scriptAttack =
                script.GetAttributeValue(&character, attributeId(Attribute::ATK));
            const std::optional<double> maxHealth = readAttribute(&character, Attribute::MAXHP);
            const std::optional<double> attack = readAttribute(&character, Attribute::ATK);

            bool match = scriptMaxHealth > 0.0 && scriptAttack > 0.0 && scriptHealth >= 0.0 &&
                         scriptHealth <= scriptMaxHealth;
            if (match && maxHealth && attack && *maxHealth > 0.0 && *attack > 0.0)
            {
                const double healthRatio = scriptMaxHealth / *maxHealth;
                const double attackRatio = scriptAttack / *attack;
                match = std::abs(healthRatio - attackRatio) <= 0.01 * healthRatio;
            }
            LOG_INFO("Battle: script attribute IDs {}: max HP {:.2f}, HP {:.2f}, ATK {:.2f}; "
                     "typed max HP {:.2f}, ATK {:.2f}",
                     match ? "match" : "do not match",
                     scriptMaxHealth,
                     scriptHealth,
                     scriptAttack,
                     maxHealth.value_or(-1.0),
                     attack.value_or(-1.0));
            return match;
        }

        bool isAlive(Script* script, SDK::AActor* actor)
        {
            if (const std::optional<double> health = readAttribute(actor, Attribute::HP))
                return *health > 0.0;
            return !script || script->GetLifeState(actor) < SDK::ECharacterLifeState::Dying;
        }

        void classify(SDK::USPBattleMonsterSystem& system, Monster& monster)
        {
            static std::unordered_map<std::int32_t, Kind> kinds;
            static int unknownLogged = 0;

            auto known = kinds.find(monster.archetypeId);
            if (known == kinds.end())
            {
                for (const auto& row : system.BattleMonsterTableContent)
                {
                    if (row.Key() != monster.archetypeId) continue;
                    const Kind kind{.type = row.Value().MonsterType,
                                    .immovable = row.Value().bImmovableMonster};
                    known = kinds.emplace(monster.archetypeId, kind).first;
                    LOG_INFO("Battle: monster archetype {} is type {}{}, boss attribute {:.0f}",
                             monster.archetypeId,
                             static_cast<int>(kind.type),
                             kind.immovable ? ", immovable" : "",
                             readAttribute(monster.actor, Attribute::Is_Boss).value_or(-1.0));
                    break;
                }
            }
            if (known != kinds.end())
            {
                const SDK::ESP_MonsterType type = known->second.type;
                monster.boss =
                    type != SDK::ESP_MonsterType::Normal && type != SDK::ESP_MonsterType::Elite;
                monster.immovable = known->second.immovable;
                return;
            }

            const std::optional<double> bossFlag = readAttribute(monster.actor, Attribute::Is_Boss);
            monster.boss = !bossFlag || *bossFlag != 0.0;
            if (unknownLogged < unknownMonsterLogLimit)
            {
                ++unknownLogged;
                LOG_INFO("Battle: monster archetype {} (instance {}) has no table row, boss "
                         "attribute {:.0f}",
                         monster.archetypeId,
                         monster.instanceId,
                         bossFlag.value_or(-1.0));
            }
        }

    } // namespace

    SDK::USPRoleManagerSystem* roleManager()
    {
        return sdk::getSystem<SDK::USPRoleManagerSystem>();
    }

    SDK::ASPGameCharacterBase* fieldedCharacter()
    {
        const SDK::USPRoleManagerSystem* manager = roleManager();
        return manager ? manager->Ca_GetCurrentCharacter() : nullptr;
    }

    std::vector<SDK::ASPGameCharacterBase*> party()
    {
        std::vector<SDK::ASPGameCharacterBase*> members;
        const SDK::USPRoleManagerSystem* manager = roleManager();
        if (!manager) return members;

        const auto add = [&](SDK::ASPGameCharacterBase* character)
        {
            if (character && std::ranges::find(members, character) == members.end())
                members.push_back(character);
        };
        add(manager->Ca_GetCurrentCharacter());
        if (const SDK::USPCharacterRegistry* registry = manager->CharacterRegistry)
        {
            for (const SDK::USPCharacterContainer* container : registry->AllContainers)
                if (container) add(container->Character);
        }
        return members;
    }

    SDK::USPNPCDebugSystem* debugSystem()
    {
        auto* system = sdk::getSystem<SDK::USPNPCDebugSystem>();
        if (system && !system->IsSystemActive)
        {
            system->ActivateSystem();
            LOG_INFO("Battle: debug system activated, monster group AI reads {}",
                     system->bStartGroupAI);
        }
        return system;
    }

    std::optional<double> readAttribute(SDK::AActor* actor, Attribute type)
    {
        static const bool present =
            has<SDK::ASPGameCharacterBase>("SPGameCharacterBase",
                                           "GetSPStructComponentContainer") &&
            has<SDK::USPStructComponentBridge>("SPStructComponentBridge", "K2_GetAttributeValue");
        static int logged = 0;

        const auto* character = present ? sdk::cast<SDK::ASPGameCharacterBase>(actor) : nullptr;
        SDK::USPStructComponentContainer* container =
            character ? character->GetSPStructComponentContainer() : nullptr;
        auto* bridge = sdk::cast<SDK::USPStructComponentBridge>(container);
        if (logged < diagnosticLimit && actor && (!bridge || logged == 0))
        {
            ++logged;
            LOG_INFO("Battle: attribute bridge of {} ({}): functions {}, container {}",
                     actor->GetName(),
                     actor->Class->GetName(),
                     present ? "present" : "missing",
                     container ? container->Class->GetName() : "none");
        }
        if (!bridge) return std::nullopt;
        return static_cast<double>(bridge->K2_GetAttributeValue(type));
    }

    Script* scriptComponent()
    {
        static sdk::WeakObject<Script> cached;
        static Clock::time_point nextScan;
        static Clock::time_point nextFullScan;
        static int logged = 0;

        if (!scriptFunctionsPresent()) return nullptr;
        if (Script* live = cached.get(); liveOwner(live)) return live;

        const Clock::time_point now = Clock::now();
        if (now < nextScan) return nullptr;
        nextScan = now + scriptScanInterval;
        const bool everywhere = now >= nextFullScan;
        if (everywhere) nextFullScan = now + scriptFullScanInterval;

        Script* found = findScript(everywhere);
        cached = found;
        if (logged < diagnosticLimit && (found || (everywhere && logged == 0)))
        {
            ++logged;
            if (found)
                LOG_INFO("Battle: script component {} on {}",
                         found->Class->GetName(),
                         found->GetOwner()->GetName());
            else
                LOG_INFO("Battle: no live script component; targeted attacks and attribute "
                         "changes are unavailable");
        }
        return found;
    }

    Script* scriptAttributes()
    {
        enum class Trust
        {
            unknown,
            trusted,
            rejected
        };
        static Trust trust = Trust::unknown;
        static Clock::time_point nextCheck;
        static int checks = 0;

        Script* script = scriptComponent();
        if (!script) return nullptr;
        if (trust == Trust::unknown && Clock::now() >= nextCheck)
        {
            SDK::ASPGameCharacterBase* character = fieldedCharacter();
            if (!character) return nullptr;
            if (attributeIdsMatch(*script, *character))
                trust = Trust::trusted;
            else if (++checks >= diagnosticLimit)
                trust = Trust::rejected;
            else
                nextCheck = Clock::now() + trustRetryInterval;
        }
        return trust == Trust::trusted ? script : nullptr;
    }

    std::vector<Monster> monstersNear(const SDK::FVector& origin, double radius)
    {
        using System = SDK::USPBattleMonsterSystem;
        static const bool present = has<System>("SPBattleMonsterSystem", "K2_GetAllMonsters") &&
                                    has<System>("SPBattleMonsterSystem", "GetMonsterIDsByActor") &&
                                    has<SDK::AActor>("Actor", "K2_GetActorLocation");

        std::vector<Monster> monsters;
        auto* system = present ? sdk::getSystem<System>() : nullptr;
        if (!system) return monsters;

        Script* script = scriptComponent();
        // The returned array is engine-allocated and never freed here.
        for (SDK::AActor* actor : system->K2_GetAllMonsters())
        {
            if (!actor) continue;
            Monster monster{.actor = actor, .location = actor->K2_GetActorLocation()};
            if ((monster.location - origin).Magnitude() > radius || !isAlive(script, actor))
                continue;
            system->GetMonsterIDsByActor(actor, &monster.instanceId, &monster.archetypeId);
            classify(*system, monster);
            monsters.push_back(monster);
        }
        return monsters;
    }

} // namespace cheat::features::battle
