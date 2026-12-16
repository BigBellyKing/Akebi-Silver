#pragma once

#include "sdk/hooks.h"

#include <optional>

// Lookups shared by the combat features. Game thread only.
namespace cheat::features::battle
{

    // Calling a generated function that is missing from this build is a null call, so each one
    // is checked once before its first use.
    template <class T>
    bool has(const char* className, const char* functionName)
    {
        return sdk::hooks::findFunction<T>(className, functionName) != nullptr;
    }

    SDK::USPRoleManagerSystem* roleManager();
    SDK::ASPGameCharacterBase* fieldedCharacter();
    // The fielded character first, then the benched party members.
    std::vector<SDK::ASPGameCharacterBase*> party();

    // Activated on first use, as the game leaves it idle outside its own debug panel.
    SDK::USPNPCDebugSystem* debugSystem();

    // Typed attribute read through the actor's struct component bridge; empty when it has none.
    std::optional<double> readAttribute(SDK::AActor* actor, SDK::ESPAttributeType type);

    // A live script component: the only reflected interface that reads and changes the battle
    // state of an explicit target actor. Null while no character or monster carries one.
    SDK::USPBluePrintComponentBase* scriptComponent();
    // The same component once its integer attribute IDs have been shown to follow
    // ESPAttributeType on the fielded character; null otherwise.
    SDK::USPBluePrintComponentBase* scriptAttributes();

    constexpr std::int32_t attributeId(SDK::ESPAttributeType type)
    {
        return static_cast<std::int32_t>(type);
    }

    struct Monster
    {
        SDK::AActor* actor = nullptr;
        SDK::FVector location;
        std::int32_t instanceId = 0;
        std::int32_t archetypeId = 0;
        // Anything that is not a normal or elite monster, and anything of unknown type.
        bool boss = true;
        bool immovable = false;
    };

    // Living battle monsters within radius (centimetres) of origin.
    std::vector<Monster> monstersNear(const SDK::FVector& origin, double radius);

} // namespace cheat::features::battle
