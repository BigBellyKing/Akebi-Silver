#include "pch.h"

#include "sdk/object.h"

#include "sdk/globals.h"

namespace sdk
{
    namespace
    {

        std::shared_mutex g_namesMutex;
        std::unordered_map<std::int32_t, std::string> g_names;

        std::string toUtf8(std::wstring_view text)
        {
            if (text.empty()) return {};
            const int size = WideCharToMultiByte(CP_UTF8,
                                                 0,
                                                 text.data(),
                                                 static_cast<int>(text.size()),
                                                 nullptr,
                                                 0,
                                                 nullptr,
                                                 nullptr);
            std::string result(static_cast<std::size_t>(size), '\0');
            WideCharToMultiByte(CP_UTF8,
                                0,
                                text.data(),
                                static_cast<int>(text.size()),
                                result.data(),
                                size,
                                nullptr,
                                nullptr);
            return result;
        }

        // Matches Dumper-7: package paths such as "/Script/Engine" collapse to their last segment.
        std::string resolveName(std::int32_t comparisonIndex)
        {
            const globals::FNameEntryAllocator* names = globals::names();
            const auto id = static_cast<std::uint32_t>(comparisonIndex);
            const std::uint32_t block = id >> 16;
            if (!names || block > names->CurrentBlock || !names->Blocks[block]) return {};

            const std::uint8_t* entry = names->Blocks[block] + (id & 0xFFFF) * 2;
            globals::FNameEntryHeader header{};
            std::memcpy(&header, entry, sizeof(header));
            const std::uint8_t* text = entry + sizeof(header);
            std::string name =
                header.isWide() ? toUtf8({reinterpret_cast<const wchar_t*>(text), header.length()})
                                : std::string(reinterpret_cast<const char*>(text), header.length());

            if (const auto slash = name.rfind('/'); slash != std::string::npos)
                name.erase(0, slash + 1);
            return name;
        }

        const std::string& cachedName(std::int32_t comparisonIndex)
        {
            {
                std::shared_lock lock(g_namesMutex);
                if (const auto it = g_names.find(comparisonIndex); it != g_names.end())
                    return it->second;
            }
            std::string name = resolveName(comparisonIndex);
            std::unique_lock lock(g_namesMutex);
            return g_names.try_emplace(comparisonIndex, std::move(name)).first->second;
        }

        std::string_view lastSegment(std::string_view path)
        {
            const auto dot = path.rfind('.');
            return dot == std::string_view::npos ? path : path.substr(dot + 1);
        }

        UObject* findOfType(std::string_view path, std::string_view typePath)
        {
            UObject* object = findObject(path);
            const UObject* type = object ? findObject(typePath) : nullptr;
            return type && object->isA(static_cast<const UStruct*>(type)) ? object : nullptr;
        }

    } // namespace

    std::string FString::toString() const
    {
        return toUtf8(toWide());
    }

    std::string FName::toString() const
    {
        const std::string& base = cachedName(ComparisonIndex);
        return Number == 0 ? base : std::format("{}_{}", base, Number - 1);
    }

    std::uintptr_t imageBase()
    {
        static const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
        return base;
    }

    std::string UObject::getName() const
    {
        return NamePrivate.toString();
    }

    std::string UObject::getPath() const
    {
        std::vector<const UObject*> chain;
        for (const UObject* object = this; object; object = object->OuterPrivate)
            chain.push_back(object);

        std::string path;
        for (auto it = chain.rbegin(); it != chain.rend(); ++it)
        {
            if (!path.empty()) path += '.';
            path += (*it)->getName();
        }
        return path;
    }

    bool UObject::isA(const UStruct* type) const
    {
        for (const UStruct* current = ClassPrivate; current; current = current->SuperStruct)
        {
            if (current == type) return true;
        }
        return false;
    }

    void UObject::processEvent(UFunction* function, void* params)
    {
        using ProcessEventFn = void (*)(UObject*, UFunction*, void*);
        reinterpret_cast<ProcessEventFn>(VTable[globals::processEventIndex()])(
            this, function, params);
    }

    bool UStruct::isChildOf(const UStruct* other) const
    {
        for (const UStruct* current = this; current; current = current->SuperStruct)
        {
            if (current == other) return true;
        }
        return false;
    }

    FProperty* UStruct::findProperty(std::string_view name) const
    {
        for (const UStruct* current = this; current; current = current->SuperStruct)
        {
            for (FField* field = current->ChildProperties; field; field = field->Next)
            {
                if (field->getName() == name) return static_cast<FProperty*>(field);
            }
        }
        return nullptr;
    }

    UFunction* UStruct::findFunction(std::string_view name) const
    {
        for (const UStruct* current = this; current; current = current->SuperStruct)
        {
            for (UField* field = current->Children; field; field = field->Next)
            {
                if (field->getName() == name) return static_cast<UFunction*>(field);
            }
        }
        return nullptr;
    }

    std::int32_t objectCount()
    {
        const globals::TUObjectArray* array = globals::objectArray();
        return array ? array->NumElements : 0;
    }

    UObject* objectAt(std::int32_t index)
    {
        const globals::TUObjectArray* array = globals::objectArray();
        const std::int32_t chunk = index / globals::elementsPerChunk;
        if (!array || index < 0 || index >= array->NumElements || chunk >= array->NumChunks ||
            !array->Objects[chunk])
            return nullptr;
        return array->Objects[chunk][index % globals::elementsPerChunk].Object;
    }

    // Scans all of GObjects; callers cache results per call site.
    UObject* findObject(std::string_view path)
    {
        const std::string_view name = lastSegment(path);
        const std::int32_t count = objectCount();
        for (std::int32_t i = 0; i < count; ++i)
        {
            UObject* object = objectAt(i);
            if (object && name.starts_with(cachedName(object->NamePrivate.ComparisonIndex)) &&
                object->getPath() == path)
                return object;
        }
        return nullptr;
    }

    UClass* findClass(std::string_view path)
    {
        return static_cast<UClass*>(findOfType(path, "CoreUObject.Class"));
    }

    UStruct* findStruct(std::string_view path)
    {
        return static_cast<UStruct*>(findOfType(path, "CoreUObject.Struct"));
    }

    UObject* defaultObject(const UClass* type)
    {
        const std::int32_t count = objectCount();
        for (std::int32_t i = 0; i < count; ++i)
        {
            UObject* object = objectAt(i);
            if (object && object->ClassPrivate == type && object->isDefaultObject()) return object;
        }
        return nullptr;
    }

} // namespace sdk
