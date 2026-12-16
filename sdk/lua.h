#pragma once

#include <cstdint>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

// Access to the game's Lua 5.4 heap (UnLua). Every read goes through ReadProcessMemory, so a
// stale pointer yields an empty result instead of a crash, and any thread may read. Writes must
// run on the game thread, where Lua runs.
namespace sdk::lua
{

    // TValue tags with the collectable bit cleared.
    enum class Tag : std::uint8_t
    {
        nil = 0x00,
        boolFalse = 0x01,
        boolTrue = 0x11,
        integer = 0x03,
        number = 0x13,
        shortString = 0x04,
        longString = 0x14,
        table = 0x05,
        luaFunction = 0x06,
        thread = 0x08,
    };

    struct Value
    {
        std::uint64_t raw = 0;
        Tag tag = Tag::nil;

        bool isNil() const
        {
            return (static_cast<std::uint8_t>(tag) & 0x0F) == 0;
        }
        bool isString() const
        {
            return tag == Tag::shortString || tag == Tag::longString;
        }
        std::uintptr_t object() const
        {
            return static_cast<std::uintptr_t>(raw);
        }
        std::optional<std::int64_t> integer() const;
        std::optional<double> number() const;
    };

    struct Entry
    {
        Value key;
        Value value;
    };

    std::optional<std::string> toString(const Value& value);
    std::vector<Entry> entries(std::uintptr_t table);
    Value field(std::uintptr_t table, std::string_view key);
    // 0 when the table has none. Class tables hold the methods of an instance table.
    std::uintptr_t metatable(std::uintptr_t table);
    // The string constants of a Lua function, which name the fields and methods it uses.
    std::vector<std::string> functionStrings(const Value& function);
    // The first bytes of a Lua closure and of its prototype, in hex, for working out a layout
    // that differs from stock Lua.
    std::string functionLayout(const Value& function);
    // Address of the value stored under a string key. Only valid until the table next grows, so
    // look it up again for every write.
    std::uintptr_t fieldSlot(std::uintptr_t table, std::string_view key);
    Value readSlot(std::uintptr_t slot);
    // Overwrites a number in place, keeping its integer or float tag; anything else is refused.
    // Numbers are not collectable, so no GC barrier is needed.
    bool setNumber(std::uintptr_t slot, double value);
    std::uintptr_t globals(std::uintptr_t globalState);

    // Follows pointers out of the given objects (UnLua's env locator holds the FLuaEnv, which
    // holds the lua_State). Cheap, but depends on UnLua's unreflected layout.
    std::uintptr_t findGlobalStateFrom(const std::vector<std::uintptr_t>& roots);

    // Searches private read-write memory for Lua's tag-method name table. Takes tens of seconds.
    std::uintptr_t scanForGlobalState(std::stop_token stop);

} // namespace sdk::lua
