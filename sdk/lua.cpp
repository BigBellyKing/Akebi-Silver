#include "pch.h"

#include "sdk/lua.h"

#include "sdk/memory.h"

#include <bit>
#include <cmath>
#include <deque>
#include <memory>
#include <unordered_set>

namespace sdk::lua
{
    namespace
    {

        // Lua 5.4 object layouts (lobject.h, lstate.h).
        constexpr std::size_t objectTag = 0x08;
        constexpr std::size_t stringShortLength = 0x0B;
        constexpr std::size_t stringLongLength = 0x10;
        constexpr std::size_t stringContents = 0x18;
        constexpr std::size_t threadGlobalState = 0x18;
        constexpr std::size_t globalRegistry = 0x40;
        constexpr std::size_t tableFlags = 0x0A;
        constexpr std::size_t tableNodeLog2 = 0x0B;
        constexpr std::size_t tableArrayLimit = 0x0C;
        constexpr std::size_t tableArray = 0x10;
        constexpr std::size_t tableNode = 0x18;
        constexpr std::size_t tableHeaderSize = 0x20;
        constexpr std::size_t tableMetatable = 0x28;
        constexpr std::size_t closureProto = 0x18;
        constexpr std::size_t protoConstantCount = 0x14;
        constexpr std::size_t protoConstants = 0x38;
        constexpr std::uint8_t protoTag = 0x0A;
        constexpr std::int32_t maxConstants = 4096;
        constexpr std::size_t closureLayoutBytes = 0x30;
        constexpr std::size_t protoLayoutBytes = 0x80;
        constexpr std::size_t valueSize = 0x10;
        constexpr std::size_t valueTag = 0x08;
        constexpr std::size_t nodeSize = 0x18;
        constexpr std::size_t nodeKeyTag = 0x09;
        constexpr std::size_t nodeKey = 0x10;
        constexpr std::uint8_t arraySizeIsHint = 0x80;
        constexpr std::uint8_t collectableBit = 0x40;
        constexpr std::uint8_t variantMask = 0x3F;
        constexpr std::int64_t globalsIndex = 2;

        constexpr std::size_t maxStringBytes = std::size_t{1} << 20;
        constexpr std::uint32_t maxArraySize = std::uint32_t{1} << 22;
        constexpr std::uint8_t maxNodeLog2 = 22;

        constexpr std::size_t probeBlockBytes = 0x200;
        constexpr std::size_t probeMaxDepth = 3;
        constexpr std::size_t probeMaxBlocks = 4096;

        constexpr std::size_t scanChunkBytes = std::size_t{1} << 20;
        constexpr std::uintptr_t maxTagMethodOffset = 0x400;

        template <class T>
        T at(const std::uint8_t* bytes, std::size_t offset)
        {
            T value{};
            std::memcpy(&value, bytes + offset, sizeof(T));
            return value;
        }

        Value valueAt(const std::uint8_t* bytes, std::size_t tagOffset)
        {
            return {at<std::uint64_t>(bytes, 0), static_cast<Tag>(bytes[tagOffset] & variantMask)};
        }

        std::optional<std::size_t> stringLength(std::uintptr_t tstring)
        {
            std::array<std::uint8_t, stringContents> header{};
            if (!memory::copy(tstring, header.data(), header.size())) return std::nullopt;
            switch (static_cast<Tag>(header[objectTag]))
            {
            case Tag::shortString:
                return header[stringShortLength];
            case Tag::longString:
                return at<std::size_t>(header.data(), stringLongLength);
            default:
                return std::nullopt;
            }
        }

        std::optional<std::string> readString(std::uintptr_t tstring)
        {
            const std::optional<std::size_t> length = stringLength(tstring);
            if (!length || *length > maxStringBytes) return std::nullopt;
            std::string text(*length, '\0');
            if (!text.empty() && !memory::copy(tstring + stringContents, text.data(), text.size()))
                return std::nullopt;
            return text;
        }

        bool stringEquals(std::uintptr_t tstring, std::string_view expected)
        {
            if (stringLength(tstring) != expected.size()) return false;
            std::string text(expected.size(), '\0');
            return memory::copy(tstring + stringContents, text.data(), text.size()) &&
                   text == expected;
        }

        std::optional<std::string> stringAtSlot(std::uintptr_t slot)
        {
            const std::optional<std::uintptr_t> tstring = memory::read<std::uintptr_t>(slot);
            return tstring ? readString(*tstring) : std::nullopt;
        }

        bool isGlobalState(std::uintptr_t state)
        {
            constexpr auto registryTag = static_cast<std::uint8_t>(Tag::table) | collectableBit;
            return memory::read<std::uint8_t>(state + globalRegistry + valueTag) == registryTag &&
                   globals(state) != 0;
        }

        std::uintptr_t globalStateOfThread(std::uintptr_t thread)
        {
            if (memory::read<std::uint8_t>(thread + objectTag) !=
                static_cast<std::uint8_t>(Tag::thread))
                return 0;
            const std::uintptr_t state =
                memory::read<std::uintptr_t>(thread + threadGlobalState).value_or(0);
            return isGlobalState(state) ? state : 0;
        }

        // In global_State, mainthread and memerrmsg directly precede tmname, which starts
        // "__index", "__newindex", "__gc".
        std::uintptr_t globalStateFromTagMethods(std::uintptr_t tagMethods)
        {
            if (stringAtSlot(tagMethods) != "__index" || stringAtSlot(tagMethods + 16) != "__gc")
                return 0;
            const std::uintptr_t mainThread =
                memory::read<std::uintptr_t>(tagMethods - 16).value_or(0);
            const std::uintptr_t state = globalStateOfThread(mainThread);
            return state && state < tagMethods && tagMethods - state <= maxTagMethodOffset ? state
                                                                                           : 0;
        }

        bool plausiblePointer(std::uintptr_t value)
        {
            constexpr std::uintptr_t lowest = 0x10000;
            constexpr std::uintptr_t highest = 0x7FFFFFFF0000;
            return value >= lowest && value < highest && value % sizeof(void*) == 0;
        }

        // Reads up to the page end when the whole block is not readable.
        std::size_t readProbeBlock(std::uintptr_t address,
                                   std::array<std::uint8_t, probeBlockBytes>& out)
        {
            constexpr std::uintptr_t pageSize = 0x1000;
            if (memory::copy(address, out.data(), out.size())) return out.size();
            const std::size_t size =
                std::min<std::size_t>(out.size(), pageSize - address % pageSize);
            return memory::copy(address, out.data(), size) ? size : 0;
        }

        struct Region
        {
            std::uintptr_t begin;
            std::size_t size;
        };

        std::vector<Region> privateReadWriteRegions(std::uintptr_t excluded)
        {
            SYSTEM_INFO system{};
            GetSystemInfo(&system);
            const auto last = reinterpret_cast<std::uintptr_t>(system.lpMaximumApplicationAddress);
            std::vector<Region> regions;
            MEMORY_BASIC_INFORMATION info{};
            for (auto address =
                     reinterpret_cast<std::uintptr_t>(system.lpMinimumApplicationAddress);
                 address < last &&
                 VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info)) ==
                     sizeof(info);
                 address = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize)
            {
                const auto base = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
                if (info.State == MEM_COMMIT && info.Type == MEM_PRIVATE &&
                    info.Protect == PAGE_READWRITE && base != excluded)
                    regions.push_back({base, info.RegionSize});
            }
            return regions;
        }

        struct VirtualFreeDeleter
        {
            void operator()(std::uint8_t* memory) const
            {
                VirtualFree(memory, 0, MEM_RELEASE);
            }
        };
        using ScanBuffer = std::unique_ptr<std::uint8_t, VirtualFreeDeleter>;

        // Each chunk extends `overlap` bytes into the next so a match across the boundary is seen.
        template <class Visit>
        bool forEachChunk(const ScanBuffer& buffer, const std::vector<Region>& regions,
                          std::size_t overlap, std::stop_token stop, Visit&& visit)
        {
            for (const Region& region : regions)
            {
                for (std::size_t offset = 0; offset < region.size; offset += scanChunkBytes)
                {
                    if (stop.stop_requested()) return false;
                    const std::size_t size =
                        std::min(scanChunkBytes + overlap, region.size - offset);
                    if (memory::copy(region.begin + offset, buffer.get(), size))
                        visit(buffer.get(), size, region.begin + offset);
                }
            }
            return true;
        }

    } // namespace

    std::optional<std::int64_t> Value::integer() const
    {
        if (tag == Tag::integer) return static_cast<std::int64_t>(raw);
        if (tag == Tag::number) return static_cast<std::int64_t>(std::bit_cast<double>(raw));
        return std::nullopt;
    }

    std::optional<double> Value::number() const
    {
        if (tag == Tag::integer) return static_cast<double>(static_cast<std::int64_t>(raw));
        if (tag == Tag::number) return std::bit_cast<double>(raw);
        return std::nullopt;
    }

    std::optional<std::string> toString(const Value& value)
    {
        return value.isString() ? readString(value.object()) : std::nullopt;
    }

    std::vector<Entry> entries(std::uintptr_t table)
    {
        std::array<std::uint8_t, tableHeaderSize> header{};
        if (!memory::copy(table, header.data(), header.size()) ||
            static_cast<Tag>(header[objectTag]) != Tag::table)
            return {};

        // luaH_realasize: with the hint bit set, the array size is alimit rounded up to a power
        // of two.
        std::uint32_t arraySize = at<std::uint32_t>(header.data(), tableArrayLimit);
        if ((header[tableFlags] & arraySizeIsHint) && arraySize != 0)
            arraySize = std::bit_ceil(arraySize);
        const auto array = at<std::uintptr_t>(header.data(), tableArray);
        const auto node = at<std::uintptr_t>(header.data(), tableNode);
        const std::uint8_t nodeLog2 = header[tableNodeLog2];

        std::vector<Entry> result;
        std::vector<std::uint8_t> bytes;
        if (array && arraySize != 0 && arraySize <= maxArraySize)
        {
            bytes.resize(std::size_t{arraySize} * valueSize);
            if (memory::copy(array, bytes.data(), bytes.size()))
            {
                for (std::uint32_t i = 0; i < arraySize; ++i)
                {
                    const Value value =
                        valueAt(bytes.data() + std::size_t{i} * valueSize, valueTag);
                    if (!value.isNil())
                        result.push_back({{std::uint64_t{i} + 1, Tag::integer}, value});
                }
            }
        }
        if (node && nodeLog2 <= maxNodeLog2)
        {
            const std::size_t count = std::size_t{1} << nodeLog2;
            bytes.resize(count * nodeSize);
            if (memory::copy(node, bytes.data(), bytes.size()))
            {
                for (std::size_t i = 0; i < count; ++i)
                {
                    const std::uint8_t* slot = bytes.data() + i * nodeSize;
                    const Value value = valueAt(slot, valueTag);
                    if (value.isNil()) continue;
                    const Value key{at<std::uint64_t>(slot, nodeKey),
                                    static_cast<Tag>(slot[nodeKeyTag] & variantMask)};
                    result.push_back({key, value});
                }
            }
        }
        return result;
    }

    Value field(std::uintptr_t table, std::string_view key)
    {
        const std::uintptr_t slot = fieldSlot(table, key);
        return slot ? readSlot(slot) : Value{};
    }

    std::uintptr_t fieldSlot(std::uintptr_t table, std::string_view key)
    {
        std::array<std::uint8_t, tableHeaderSize> header{};
        if (!memory::copy(table, header.data(), header.size()) ||
            static_cast<Tag>(header[objectTag]) != Tag::table)
            return 0;
        const auto node = at<std::uintptr_t>(header.data(), tableNode);
        const std::uint8_t nodeLog2 = header[tableNodeLog2];
        if (!node || nodeLog2 > maxNodeLog2) return 0;

        const std::size_t count = std::size_t{1} << nodeLog2;
        std::vector<std::uint8_t> bytes(count * nodeSize);
        if (!memory::copy(node, bytes.data(), bytes.size())) return 0;
        for (std::size_t i = 0; i < count; ++i)
        {
            const std::uint8_t* slot = bytes.data() + i * nodeSize;
            const auto keyTag = static_cast<Tag>(slot[nodeKeyTag] & variantMask);
            if (valueAt(slot, valueTag).isNil() ||
                (keyTag != Tag::shortString && keyTag != Tag::longString))
                continue;
            if (stringEquals(at<std::uintptr_t>(slot, nodeKey), key)) return node + i * nodeSize;
        }
        return 0;
    }

    std::uintptr_t metatable(std::uintptr_t table)
    {
        if (memory::read<std::uint8_t>(table + objectTag) != static_cast<std::uint8_t>(Tag::table))
            return 0;
        const std::uintptr_t meta =
            memory::read<std::uintptr_t>(table + tableMetatable).value_or(0);
        return memory::read<std::uint8_t>(meta + objectTag) == static_cast<std::uint8_t>(Tag::table)
                   ? meta
                   : 0;
    }

    std::vector<std::string> functionStrings(const Value& function)
    {
        if (function.tag != Tag::luaFunction) return {};
        const std::uintptr_t proto =
            memory::read<std::uintptr_t>(function.object() + closureProto).value_or(0);
        if (memory::read<std::uint8_t>(proto + objectTag) != protoTag) return {};
        const std::int32_t count =
            memory::read<std::int32_t>(proto + protoConstantCount).value_or(0);
        const std::uintptr_t constants =
            memory::read<std::uintptr_t>(proto + protoConstants).value_or(0);
        if (count <= 0 || count > maxConstants || !constants) return {};

        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(count) * valueSize);
        if (!memory::copy(constants, bytes.data(), bytes.size())) return {};
        std::vector<std::string> result;
        for (std::size_t i = 0; i < bytes.size(); i += valueSize)
        {
            if (std::optional<std::string> text = toString(valueAt(bytes.data() + i, valueTag)))
                result.push_back(std::move(*text));
        }
        return result;
    }

    std::string functionLayout(const Value& function)
    {
        const auto hex = [](std::uintptr_t address, std::size_t size)
        {
            std::vector<std::uint8_t> bytes(size);
            if (!memory::copy(address, bytes.data(), bytes.size()))
                return std::string(" unreadable");
            std::string text;
            for (const std::uint8_t byte : bytes)
                text += std::format(" {:02X}", byte);
            return text;
        };
        if (function.tag != Tag::luaFunction) return "not a Lua function";
        const std::uintptr_t proto =
            memory::read<std::uintptr_t>(function.object() + closureProto).value_or(0);
        return std::format("closure{} | prototype at 0x{:X}{}",
                           hex(function.object(), closureLayoutBytes),
                           proto,
                           hex(proto, protoLayoutBytes));
    }

    Value readSlot(std::uintptr_t slot)
    {
        std::array<std::uint8_t, valueSize> bytes{};
        return memory::copy(slot, bytes.data(), bytes.size()) ? valueAt(bytes.data(), valueTag)
                                                              : Value{};
    }

    bool setNumber(std::uintptr_t slot, double value)
    {
        switch (readSlot(slot).tag)
        {
        case Tag::integer:
            return memory::write(slot, static_cast<std::int64_t>(std::llround(value)));
        case Tag::number:
            return memory::write(slot, value);
        default:
            return false;
        }
    }

    std::uintptr_t globals(std::uintptr_t globalState)
    {
        std::array<std::uint8_t, valueSize> registry{};
        if (!memory::copy(globalState + globalRegistry, registry.data(), registry.size())) return 0;
        const Value registryTable = valueAt(registry.data(), valueTag);
        if (registryTable.tag != Tag::table) return 0;
        for (const Entry& entry : entries(registryTable.object()))
        {
            if (entry.key.integer() == globalsIndex && entry.value.tag == Tag::table)
                return entry.value.object();
        }
        return 0;
    }

    std::uintptr_t findGlobalStateFrom(const std::vector<std::uintptr_t>& roots)
    {
        std::deque<std::pair<std::uintptr_t, std::size_t>> pending;
        for (const std::uintptr_t root : roots)
            pending.emplace_back(root, 0);

        std::unordered_set<std::uintptr_t> visited;
        std::array<std::uint8_t, probeBlockBytes> block{};
        while (!pending.empty() && visited.size() < probeMaxBlocks)
        {
            const auto [address, depth] = pending.front();
            pending.pop_front();
            if (!visited.insert(address).second) continue;

            const std::size_t size = readProbeBlock(address, block);
            for (std::size_t offset = 0; offset + sizeof(void*) <= size; offset += sizeof(void*))
            {
                const auto value = at<std::uintptr_t>(block.data(), offset);
                if (!plausiblePointer(value)) continue;
                if (const std::uintptr_t state = globalStateOfThread(value)) return state;
                if (depth + 1 < probeMaxDepth) pending.emplace_back(value, depth + 1);
            }
        }
        return 0;
    }

    std::uintptr_t scanForGlobalState(std::stop_token stop)
    {
        const ScanBuffer buffer{static_cast<std::uint8_t*>(VirtualAlloc(
            nullptr, scanChunkBytes + probeBlockBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))};
        if (!buffer) return 0;
        const std::vector<Region> regions =
            privateReadWriteRegions(reinterpret_cast<std::uintptr_t>(buffer.get()));

        constexpr std::string_view needle{"__newindex", sizeof("__newindex")};
        const std::boyer_moore_horspool_searcher searcher{needle.begin(), needle.end()};
        std::vector<std::uintptr_t> headers;
        const bool scanned =
            forEachChunk(buffer,
                         regions,
                         needle.size() - 1,
                         stop,
                         [&](const std::uint8_t* data, std::size_t size, std::uintptr_t source)
                         {
                             const auto* begin = reinterpret_cast<const char*>(data);
                             const auto* end = begin + size;
                             const std::size_t owned = std::min(size, scanChunkBytes);
                             for (const char* hit = std::search(begin, end, searcher); hit != end;
                                  hit = std::search(hit + 1, end, searcher))
                             {
                                 const auto offset = static_cast<std::size_t>(hit - begin);
                                 if (offset >= owned) break;
                                 const std::uintptr_t header = source + offset - stringContents;
                                 if (stringEquals(header, "__newindex")) headers.push_back(header);
                             }
                         });
        if (!scanned || headers.empty()) return 0;
        std::ranges::sort(headers);

        std::uintptr_t found = 0;
        forEachChunk(buffer,
                     regions,
                     0,
                     stop,
                     [&](const std::uint8_t* data, std::size_t size, std::uintptr_t source)
                     {
                         for (std::size_t offset = 0; !found && offset + sizeof(void*) <= size;
                              offset += sizeof(void*))
                         {
                             const auto value = at<std::uintptr_t>(data, offset);
                             if (value < headers.front() || value > headers.back() ||
                                 !std::ranges::binary_search(headers, value))
                                 continue;
                             found = globalStateFromTagMethods(source + offset - sizeof(void*));
                         }
                     });
        return found;
    }

} // namespace sdk::lua
