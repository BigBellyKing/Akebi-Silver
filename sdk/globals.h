#pragma once

#include "sdk/object.h"

#include <cstddef>
#include <cstdint>

// Engine globals are located at runtime from their memory layout and by name, so a game update
// does not need new image offsets.
namespace sdk::globals
{

    inline constexpr std::int32_t elementsPerChunk = 0x10000;

    struct FUObjectItem
    {
        UObject* Object;
        std::uint8_t Pad_8[0x10];
    };
    static_assert(sizeof(FUObjectItem) == 0x18);

    // FUObjectArray::ObjObjects
    struct TUObjectArray
    {
        FUObjectItem** Objects;
        FUObjectItem* PreAllocatedObjects;
        std::int32_t MaxElements;
        std::int32_t NumElements;
        std::int32_t MaxChunks;
        std::int32_t NumChunks;
    };

    // FNamePool::Entries. An FName comparison index is (block << 16) | (byte offset / 2).
    struct FNameEntryAllocator
    {
        void* Lock;
        std::uint32_t CurrentBlock;
        std::uint32_t CurrentByteCursor;
        std::uint8_t* Blocks[8192];
    };

    // Precedes the characters of every pool entry; wide entries hold UTF-16.
    struct FNameEntryHeader
    {
        std::uint16_t Value;

        bool isWide() const
        {
            return (Value & 1) != 0;
        }
        std::size_t length() const
        {
            return Value >> 6;
        }
    };

    // Run in order; each needs the ones before it.
    bool locateObjects();
    bool locateNames();
    bool locateProcessEvent();
    // Points the Dumper-7 SDK in cppsdk/ at the located globals; needs ProcessEvent.
    bool bindGeneratedSdk();

    // Null until located.
    const TUObjectArray* objectArray();
    const FNameEntryAllocator* names();
    void* processEvent();

    // Throws until located.
    std::size_t processEventIndex();

} // namespace sdk::globals
