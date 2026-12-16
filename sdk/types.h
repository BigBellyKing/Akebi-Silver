#pragma once

#include <cwchar>
#include <cstdint>
#include <string>
#include <string_view>

namespace sdk
{

    template <class T>
    struct TArray
    {
        T* Data = nullptr;
        std::int32_t Num = 0;
        std::int32_t Max = 0;

        std::int32_t size() const
        {
            return Num;
        }
        bool empty() const
        {
            return Num <= 0;
        }
        bool isValidIndex(std::int32_t index) const
        {
            return Data && index >= 0 && index < Num;
        }

        T& operator[](std::int32_t index)
        {
            return Data[index];
        }
        const T& operator[](std::int32_t index) const
        {
            return Data[index];
        }

        T* begin()
        {
            return Data;
        }
        T* end()
        {
            return Data + Num;
        }
        const T* begin() const
        {
            return Data;
        }
        const T* end() const
        {
            return Data + Num;
        }
    };
    static_assert(sizeof(TArray<int>) == 0x10);

    // Non-owning: points at caller memory, valid as an input parameter only. Strings returned by
    // the game are allocated by the engine allocator and are leaked after conversion.
    struct FString : TArray<wchar_t>
    {
        FString() = default;
        explicit FString(const wchar_t* text)
        {
            Data = const_cast<wchar_t*>(text);
            Num = static_cast<std::int32_t>(std::wcslen(text)) + 1;
            Max = Num;
        }

        std::wstring toWide() const
        {
            return Data && Num > 0 ? std::wstring(Data, static_cast<std::size_t>(Num - 1))
                                   : std::wstring();
        }
        std::string toString() const;
    };

    struct FName
    {
        std::int32_t ComparisonIndex = 0;
        std::uint32_t Number = 0;

        bool isNone() const
        {
            return ComparisonIndex == 0 && Number == 0;
        }
        std::string toString() const;
        bool operator==(const FName&) const = default;
    };
    static_assert(sizeof(FName) == 0x8);

} // namespace sdk
