#include "pch.h"

#include "sdk/globals.h"

#include <cppsdk/SDK/CoreUObject_classes.hpp>

namespace sdk::globals
{
    namespace
    {

        // Stands in for FName::AppendString, which the generated SDK calls with its own buffer.
        void appendString(const FName* name, FString& out)
        {
            const std::string text = name->toString();
            const std::int32_t start = std::max(out.Num - 1, 0);
            const std::int32_t capacity = out.Max - start - 1;
            if (!out.Data || capacity <= 0) return;

            const int written = MultiByteToWideChar(CP_UTF8,
                                                    0,
                                                    text.data(),
                                                    static_cast<int>(text.size()),
                                                    out.Data + start,
                                                    capacity);
            out.Data[start + written] = L'\0';
            out.Num = start + written + 1;
        }

        // Stands in for UObject::FindFunctionChecked; the name arrives as a packed FName.
        UFunction* findFunctionChecked(const UObject* object, std::uint64_t packedName)
        {
            FName name;
            std::memcpy(&name, &packedName, sizeof(name));
            return object->ClassPrivate->findFunction(name.toString());
        }

        // The generated SDK adds its image base back, so addresses outside the image work too.
        template <class T>
        std::intptr_t imageRelative(T* address)
        {
            return static_cast<std::intptr_t>(reinterpret_cast<std::uintptr_t>(address) -
                                              SDK::InSDKUtils::GetImageBase());
        }

    } // namespace

    bool bindGeneratedSdk()
    {
        SDK::Offsets::GObjects = imageRelative(objectArray());
        SDK::Offsets::GNames = imageRelative(names());
        SDK::Offsets::ProcessEvent = imageRelative(processEvent());
        SDK::Offsets::ProcessEventIdx = static_cast<std::int32_t>(processEventIndex());
        SDK::Offsets::AppendString = imageRelative(&appendString);
        SDK::Offsets::FindFunctionChecked = imageRelative(&findFunctionChecked);

        const SDK::UObject* first = SDK::UObject::GObjects->GetByIndex(0);
        return SDK::UObject::GObjects->Num() == objectCount() && first &&
               first->GetName() == "CoreUObject";
    }

} // namespace sdk::globals
