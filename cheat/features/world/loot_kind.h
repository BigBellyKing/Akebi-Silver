#pragma once

#include <string_view>

namespace cheat::features::loot
{
    enum class Kind
    {
        none,
        chest,
        crate,
        food,
        resource
    };

    // ESP groups safes with chests and unrecognized collectables with materials.
    // Only known inventory sources may gain range or trigger a pickup.
    constexpr Kind classify(std::string_view name)
    {
        constexpr std::string_view prefix = "BP_InteractableActorCollectable";
        if (!name.starts_with(prefix) || !name.ends_with("_C")) return Kind::none;
        name.remove_prefix(prefix.size());
        name.remove_suffix(2);

        if (name == "_ChestSmall" || name == "_ChestMedium" || name == "_ChestLarge" ||
            name == "_ChestLightPillarRare" || name == "_ChestLightPillarSuperRare" ||
            name == "Normal_SkyChesh")
            return Kind::chest;
        if (name == "_PersistenceWoodBox" || name == "_PersistenceBoxBase") return Kind::crate;

        // Numbered variants use the same item family (bread1, WhiteSand03, etc.).
        const auto end = name.find_last_not_of("0123456789");
        if (end == std::string_view::npos) return Kind::none;
        const auto family = name.substr(0, end + 1);
        if (family == "_DropFlyingRank" && family.size() < name.size()) return Kind::resource;
        if (!family.starts_with("Normal_")) return Kind::none;
        const auto item = family.substr(7);
        if (item == "bread" || item == "cake" || item == "apple" || item == "BBQ" ||
            item == "Cafe" || item == "food" || item == "drunk" || item == "milk" ||
            item == "pijiu" || item == "pisa")
            return Kind::food;
        if (item == "Silver" || item == "WhiteSand" || item == "FireParasol" || item == "Snail" ||
            item == "Mistletoe" || item == "flower")
            return Kind::resource;
        return Kind::none;
    }
} // namespace cheat::features::loot
