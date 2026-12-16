#pragma once

#include <Windows.h>

#include <cstddef>
#include <cstdint>
#include <optional>

// The game's crash handler ends the process on any access violation, even one our own SEH would
// catch, so memory that may be invalid is copied with ReadProcessMemory, which fails instead.
namespace sdk::memory
{

    inline bool copy(std::uintptr_t address, void* out, std::size_t size)
    {
        SIZE_T copied = 0;
        return address &&
               ReadProcessMemory(GetCurrentProcess(),
                                 reinterpret_cast<const void*>(address),
                                 out,
                                 size,
                                 &copied) &&
               copied == size;
    }

    template <class T>
    std::optional<T> read(std::uintptr_t address)
    {
        T value{};
        if (!copy(address, &value, sizeof(T))) return std::nullopt;
        return value;
    }

    template <class T>
    bool write(std::uintptr_t address, const T& value)
    {
        SIZE_T written = 0;
        return address &&
               WriteProcessMemory(GetCurrentProcess(),
                                  reinterpret_cast<void*>(address),
                                  &value,
                                  sizeof(T),
                                  &written) &&
               written == sizeof(T);
    }

} // namespace sdk::memory
