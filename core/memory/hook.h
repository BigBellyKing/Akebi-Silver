#pragma once

#include <atomic>
#include <chrono>
#include <type_traits>

namespace core::hook
{

    bool initialize();
    void disableAll();
    void uninitialize();

    bool createRaw(void* target, void* detour, void** original);

    template <class Fn>
        requires std::is_pointer_v<Fn> && std::is_function_v<std::remove_pointer_t<Fn>>
    bool create(void* target, Fn detour, Fn& original)
    {
        return createRaw(
            target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original));
    }

    inline void* vtableEntry(const void* object, std::size_t index)
    {
        return (*static_cast<void* const* const*>(object))[index];
    }

    // Every detour holds one so unload can wait until no thread is still executing our code.
    class InFlight
    {
        public:
        InFlight() noexcept
        {
            s_count.fetch_add(1, std::memory_order_acq_rel);
        }
        ~InFlight()
        {
            s_count.fetch_sub(1, std::memory_order_acq_rel);
        }
        InFlight(const InFlight&) = delete;
        InFlight& operator=(const InFlight&) = delete;

        static bool waitIdle(std::chrono::milliseconds timeout);

        private:
        static inline std::atomic<int> s_count{0};
    };

} // namespace core::hook
