#pragma once

#include "sdk/game.h"

#include <cstdint>
#include <functional>

namespace sdk::hooks
{

    // Callbacks around reflected functions, through one hook on UObject::ProcessEvent that is
    // installed with the first callback. Only calls made on the game thread reach them, and
    // only calls dispatched through ProcessEvent: Blueprint, Lua and generated-SDK calls, not
    // native-to-native ones.
    using PreCallback = std::function<bool(SDK::UObject* object, void* params)>;
    using PostCallback = std::function<void(SDK::UObject* object, void* params)>;
    using Handle = std::uint64_t;

    // Null when the class or the function is not in this build.
    template <class T>
    SDK::UFunction* findFunction(const char* className, const char* functionName)
    {
        const SDK::UClass* type = T::StaticClass();
        return type ? type->GetFunction(className, functionName) : nullptr;
    }

    // Game thread only; throw when the hook cannot be installed. A pre callback returning
    // false skips the original function.
    Handle addPre(SDK::UFunction* function, PreCallback callback);
    Handle addPost(SDK::UFunction* function, PostCallback callback);
    void remove(Handle handle);

} // namespace sdk::hooks
