#pragma once

#include "sdk/types.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sdk
{

    struct UClass;
    struct UFunction;
    struct UStruct;
    struct FField;
    struct FProperty;

    inline constexpr std::int32_t RF_ClassDefaultObject = 0x10;

    inline constexpr std::uint64_t CPF_ConstParm = 0x2;
    inline constexpr std::uint64_t CPF_Parm = 0x80;
    inline constexpr std::uint64_t CPF_OutParm = 0x100;
    inline constexpr std::uint64_t CPF_ReturnParm = 0x400;
    inline constexpr std::uint64_t CPF_ReferenceParm = 0x8000000;

    inline constexpr std::uint32_t FUNC_Native = 0x400;
    inline constexpr std::uint32_t FUNC_HasOutParms = 0x400000;

    struct UObject
    {
        void** VTable;
        std::int32_t ObjectFlags;
        std::int32_t InternalIndex;
        UClass* ClassPrivate;
        FName NamePrivate;
        UObject* OuterPrivate;

        std::string getName() const;
        // "Package.Outer.Name", the form used by the Dumper-7 dumps and sdk_index.
        std::string getPath() const;
        bool isA(const UStruct* type) const;
        bool isDefaultObject() const
        {
            return (ObjectFlags & RF_ClassDefaultObject) != 0;
        }
        void processEvent(UFunction* function, void* params);

        template <class T>
        bool isA() const
        {
            return isA(T::StaticClass());
        }

        template <class T>
        T* cast()
        {
            return isA<T>() ? static_cast<T*>(this) : nullptr;
        }
    };

    struct UField : UObject
    {
        UField* Next;
    };

    struct UStruct : UField
    {
        std::uint8_t Pad_30[0x10];
        UStruct* SuperStruct;
        UField* Children;
        FField* ChildProperties;
        std::int32_t PropertiesSize;
        std::int32_t MinAlignment;
        std::uint8_t Pad_60[0x50];

        bool isChildOf(const UStruct* other) const;
        FProperty* findProperty(std::string_view name) const;
        UFunction* findFunction(std::string_view name) const;
    };

    struct UClass : UStruct
    {
    };
    struct UFunction : UStruct
    {
        std::uint32_t FunctionFlags;
    };
    struct UScriptStruct : UStruct
    {
    };

    struct FFieldClass
    {
        FName Name;
    };

    struct FField
    {
        void* VTable;
        FFieldClass* ClassPrivate;
        void* Owner;
        FField* Next;
        FName NamePrivate;
        std::int32_t ObjFlags;

        std::string getName() const
        {
            return NamePrivate.toString();
        }
        std::string getClassName() const
        {
            return ClassPrivate ? ClassPrivate->Name.toString() : std::string();
        }
    };

    struct FProperty : FField
    {
        std::int32_t ArrayDim;
        std::int32_t ElementSize;
        std::uint64_t PropertyFlags;
        std::uint8_t Pad_40[0x4];
        std::int32_t Offset;
        std::uint8_t Pad_48[0x28];

        std::int32_t totalSize() const
        {
            return ElementSize * ArrayDim;
        }
    };

    struct FBoolProperty : FProperty
    {
        std::uint8_t FieldSize;
        std::uint8_t ByteOffset;
        std::uint8_t ByteMask;
        std::uint8_t FieldMask;
    };

    static_assert(sizeof(UObject) == 0x28);
    static_assert(sizeof(UField) == 0x30);
    static_assert(offsetof(UStruct, SuperStruct) == 0x40);
    static_assert(offsetof(UStruct, ChildProperties) == 0x50);
    static_assert(offsetof(UStruct, PropertiesSize) == 0x58);
    static_assert(sizeof(UStruct) == 0xB0);
    static_assert(offsetof(UFunction, FunctionFlags) == 0xB0);
    static_assert(offsetof(FField, NamePrivate) == 0x20);
    static_assert(sizeof(FField) == 0x30);
    static_assert(offsetof(FProperty, Offset) == 0x44);
    static_assert(sizeof(FProperty) == 0x70);
    static_assert(offsetof(FBoolProperty, FieldMask) == 0x73);

    std::uintptr_t imageBase();

    std::int32_t objectCount();
    UObject* objectAt(std::int32_t index);

    UObject* findObject(std::string_view path);
    UClass* findClass(std::string_view path);
    UStruct* findStruct(std::string_view path);
    UObject* defaultObject(const UClass* type);

    template <class Fn>
    void forEachObject(Fn&& fn)
    {
        const std::int32_t count = objectCount();
        for (std::int32_t i = 0; i < count; ++i)
        {
            if (UObject* object = objectAt(i)) fn(object);
        }
    }

} // namespace sdk
