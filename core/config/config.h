#pragma once

#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace core::config
{

    void initialize(const std::filesystem::path& directory);
    void markDirty();
    void tick();
    void flush();

    std::vector<std::string> profiles();
    std::string activeProfile();
    bool changedOnDisk();
    bool reloadProfile();
    bool loadProfile(std::string_view name);
    bool saveProfileAs(std::string_view name);

    class FieldBase
    {
        public:
        FieldBase(const FieldBase&) = delete;
        FieldBase& operator=(const FieldBase&) = delete;

        const std::string& path() const
        {
            return m_path;
        }

        virtual bool accepts(const nlohmann::json& value) const = 0;
        virtual void load(const nlohmann::json& value) = 0;
        virtual nlohmann::json save() const = 0;
        virtual void reset() = 0;

        protected:
        explicit FieldBase(std::string path)
            : m_path(std::move(path))
        {
        }
        ~FieldBase() = default;

        // Called by the most-derived constructor/destructor so the registry never sees a partially
        // built object.
        void attach();
        void detach();

        private:
        std::string m_path;
    };

    template <class T>
    class Field final : public FieldBase
    {
        public:
        Field(std::string path, T defaultValue)
            : FieldBase(std::move(path))
            , m_default(defaultValue)
            , m_value(std::move(defaultValue))
        {
            attach();
        }
        ~Field()
        {
            detach();
        }

        T get() const
        {
            std::scoped_lock lock(m_mutex);
            return m_value;
        }

        void set(T value)
        {
            {
                std::scoped_lock lock(m_mutex);
                if (m_value == value) return;
                m_value = std::move(value);
            }
            markDirty();
        }

        operator T() const
        {
            return get();
        }
        const T& defaultValue() const
        {
            return m_default;
        }

        bool accepts(const nlohmann::json& value) const override
        {
            try
            {
                (void)value.get<T>();
                return true;
            }
            catch (const std::exception&)
            {
                return false;
            }
        }

        void load(const nlohmann::json& value) override
        {
            try
            {
                T loaded = value.get<T>();
                std::scoped_lock lock(m_mutex);
                m_value = std::move(loaded);
            }
            catch (const std::exception&)
            {
                reset();
            }
        }

        nlohmann::json save() const override
        {
            return get();
        }

        void reset() override
        {
            std::scoped_lock lock(m_mutex);
            m_value = m_default;
        }

        private:
        mutable std::mutex m_mutex;
        const T m_default;
        T m_value;
    };

} // namespace core::config

namespace core
{
    template <class T>
    using Field = config::Field<T>;
}
