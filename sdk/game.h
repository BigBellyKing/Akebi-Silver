#pragma once

#include <cppsdk/SDK/Engine_classes.hpp>
#include <cppsdk/SDK/SPGameCore_classes.hpp>
#include <cppsdk/SDK/SPGameFramework_classes.hpp>

#include <cstdint>
#include <vector>

// Entry points into the generated SDK (namespace SDK, cppsdk/). Game thread only. Its member
// offsets are baked from a dump of one game build and a missing function is a null call, so
// regenerate cppsdk after a game update.
namespace sdk
{

    SDK::UWorld* getWorld();
    SDK::UGameInstance* getGameInstance();
    SDK::APlayerController* getLocalPlayerController();

    template <class T>
    T* cast(SDK::UObject* object)
    {
        return object && object->IsA(T::StaticClass()) ? static_cast<T*>(object) : nullptr;
    }

    // Systems registered with SPGameSystemManager, e.g. getSystem<SDK::USPRoleManagerSystem>().
    template <class T>
    T* getSystem()
    {
        SDK::UGameInstance* gameInstance = getGameInstance();
        SDK::USPGameSystemManager* manager =
            gameInstance ? SDK::USPGameSystemManager::Get(gameInstance) : nullptr;
        return manager ? cast<T>(manager->GetGameSystem(T::StaticClass())) : nullptr;
    }

    // SP characters keep their game components outside the stock component list; falls back to
    // the stock lookup.
    template <class T>
    T* findComponent(SDK::AActor* actor)
    {
        if (!actor) return nullptr;
        SDK::UActorComponent* component = nullptr;
        if (auto* character = cast<SDK::ASPGameCharacterBase>(actor))
            component = character->GetSPComponentByClass(T::StaticClass());
        if (!component) component = actor->GetComponentByClass(T::StaticClass());
        return cast<T>(component);
    }

    // Calls visit(T&) for every live instance, skipping class default objects.
    template <class T, class Visit>
    void forEachInstance(Visit&& visit)
    {
        const SDK::UClass* type = T::StaticClass();
        const std::int32_t count = SDK::UObject::GObjects->Num();
        for (std::int32_t i = 0; i < count; ++i)
        {
            SDK::UObject* object = SDK::UObject::GObjects->GetByIndex(i);
            if (object && object->IsA(type) && !object->IsDefaultObject())
                visit(static_cast<T&>(*object));
        }
    }

    template <class T>
    std::vector<T*> findInstances()
    {
        std::vector<T*> result;
        forEachInstance<T>([&](T& object) { result.push_back(&object); });
        return result;
    }

    // Survives the object being destroyed: get() returns null once its GObjects slot no longer
    // holds it.
    template <class T>
    class WeakObject
    {
        public:
        WeakObject() = default;
        WeakObject(T* object)
            : m_object(object)
            , m_index(object ? object->Index : -1)
        {
        }

        T* get() const
        {
            return m_object && SDK::UObject::GObjects->GetByIndex(m_index) == m_object ? m_object
                                                                                       : nullptr;
        }
        explicit operator bool() const
        {
            return get() != nullptr;
        }
        bool operator==(const T* other) const
        {
            return m_object == other;
        }

        private:
        T* m_object = nullptr;
        std::int32_t m_index = -1;
    };

} // namespace sdk
