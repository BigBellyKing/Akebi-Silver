#include "pch.h"

#include "core/feature/feature_manager.h"

#include "core/log.h"
#include "core/ui/notify.h"

#include <thread>

namespace core
{

    class FeatureRunner
    {
        public:
        static void update(Feature& feature, float deltaSeconds, bool stopping);
        static void deactivate(Feature& feature);

        private:
        template <class Fn>
        static bool guarded(Feature& feature, std::string_view stage, Fn&& fn);
    };

    namespace
    {

        constexpr DWORD cppExceptionCode = 0xE06D7363;

        std::vector<features::Section> g_sections;
        std::vector<std::unique_ptr<Feature>> g_features;

        std::mutex g_postMutex;
        std::vector<std::function<void()>> g_posted;

        std::atomic<bool> g_stopping{false};
        std::atomic<bool> g_stopped{false};
        std::atomic<bool> g_ticked{false};
        std::chrono::steady_clock::time_point g_lastTick{};

        int sehFilter(DWORD code)
        {
            return code == cppExceptionCode ? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER;
        }

        // No C++ objects with destructors may live in this frame because of __try.
        bool callWithSeh(void (*thunk)(void*), void* context, DWORD& code)
        {
            __try
            {
                thunk(context);
                return true;
            }
            __except (sehFilter(code = GetExceptionCode()))
            {
                return false;
            }
        }

        template <class Fn>
        void runSafe(Fn& fn)
        {
            DWORD code = 0;
            if (!callWithSeh([](void* context) { (*static_cast<Fn*>(context))(); }, &fn, code))
                throw std::runtime_error(std::format("SEH exception 0x{:08X}", code));
        }

    } // namespace

    template <class Fn>
    bool FeatureRunner::guarded(Feature& feature, std::string_view stage, Fn&& fn)
    {
        try
        {
            runSafe(fn);
            return true;
        }
        catch (const std::exception& e)
        {
            LOG_ERROR("{} {} failed: {}", feature.info().name, stage, e.what());
            ui::notify::push(ui::notify::Type::error,
                             std::format("{} disabled: {}", feature.info().name, e.what()));
            return false;
        }
    }

    void FeatureRunner::deactivate(Feature& feature)
    {
        if (!feature.m_active) return;
        feature.m_active = false;
        guarded(feature, "onDisable", [&] { feature.onDisable(); });
    }

    void FeatureRunner::update(Feature& feature, float deltaSeconds, bool stopping)
    {
        const bool wanted = !stopping && feature.isEnabled();
        if (!wanted)
        {
            deactivate(feature);
            if (!stopping && !feature.m_idleFaulted)
                feature.m_idleFaulted = !guarded(feature, "onIdle", [&] { feature.onIdle(); });
            return;
        }

        bool ok = true;
        if (!feature.m_active)
        {
            feature.m_active = true;
            ok = guarded(feature, "onEnable", [&] { feature.onEnable(); });
        }
        if (ok) ok = guarded(feature, "onTick", [&] { feature.onTick(deltaSeconds); });
        if (ok) return;

        deactivate(feature);
        if (feature.info().toggleable)
            feature.setEnabled(false);
        else
            feature.m_faulted = true;
    }

    namespace features
    {

        void addSection(Section section)
        {
            g_sections.push_back(std::move(section));
        }

        Feature& add(std::unique_ptr<Feature> feature)
        {
            return *g_features.emplace_back(std::move(feature));
        }

        const std::vector<Section>& sections()
        {
            return g_sections;
        }

        const std::vector<std::unique_ptr<Feature>>& all()
        {
            return g_features;
        }

        void post(std::function<void()> task)
        {
            std::scoped_lock lock(g_postMutex);
            g_posted.push_back(std::move(task));
        }

        void tick()
        {
            if (g_stopped) return;
            g_ticked = true;

            std::vector<std::function<void()>> posted;
            {
                std::scoped_lock lock(g_postMutex);
                posted.swap(g_posted);
            }
            for (auto& task : posted)
            {
                try
                {
                    runSafe(task);
                }
                catch (const std::exception& e)
                {
                    LOG_ERROR("Posted task failed: {}", e.what());
                    ui::notify::push(ui::notify::Type::error, e.what());
                }
            }

            const auto now = std::chrono::steady_clock::now();
            const float deltaSeconds = g_lastTick == std::chrono::steady_clock::time_point{}
                                           ? 0.0f
                                           : std::chrono::duration<float>(now - g_lastTick).count();
            g_lastTick = now;

            const bool stopping = g_stopping;
            for (const auto& feature : g_features)
                FeatureRunner::update(*feature, deltaSeconds, stopping);
            if (stopping) g_stopped = true;
        }

        bool stop(std::chrono::milliseconds timeout)
        {
            g_stopping = true;
            if (!g_ticked) return true;
            const auto deadline = std::chrono::steady_clock::now() + timeout;
            while (!g_stopped)
            {
                if (std::chrono::steady_clock::now() >= deadline) return false;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            return true;
        }

        void clear()
        {
            g_features.clear();
            g_sections.clear();
        }

    } // namespace features
} // namespace core
