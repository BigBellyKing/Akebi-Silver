#include "pch.h"

#include "sdk/game.h"

namespace sdk
{

    SDK::UWorld* getWorld()
    {
        return SDK::UWorld::GetWorld();
    }

    SDK::UGameInstance* getGameInstance()
    {
        SDK::UWorld* world = getWorld();
        return world ? world->OwningGameInstance : nullptr;
    }

    SDK::APlayerController* getLocalPlayerController()
    {
        SDK::UGameInstance* gameInstance = getGameInstance();
        if (!gameInstance) return nullptr;
        const auto& players = gameInstance->LocalPlayers;
        return players.IsValidIndex(0) && players[0] ? players[0]->PlayerController : nullptr;
    }

} // namespace sdk
