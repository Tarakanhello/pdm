#ifndef JOBPARAMS_H
#define JOBPARAMS_H

#include <format>
#include <map>
#include <stdexcept>
#include <string>

namespace pdm::shared
{
    /**
     * @brief Контейнер для передачи динамических параметров в модули.
     *
     * Позволяет ядру (Core) передавать произвольный набор параметров (ключ-значение)
     * в модуль, не зная заранее, какие именно параметры нужны конкретному модулю.
     * Модули сами извлекают нужные им ключи.
     */
    class JobParams
    {
    private:
        /**
         * @brief Хранилище параметров.
         *
         * Используется std::less<> (прозрачный компаратор) для того, чтобы
         * можно было искать по std::string_view без создания временной std::string,
         * что повышает производительность.
         */
        std::map<std::string, std::string, std::less<>> m_params;

        template<typename T>
        static T parseValue(const std::string& s, T fallback)
        {
            if constexpr (std::is_same_v<T, bool>)
            {
                if(s == "true" || s == "1")
                {
                    return true;
                }
                if(s == "false" || s == "0")
                {
                    return false;
                }

                return fallback;
            }
            else if constexpr (std::is_same_v<T, int>)
            {
                try { return std::stoi(s); }
                catch (...) { return fallback; }
            }
            else if constexpr (std::is_same_v<T, std::string>)
            {
                return s;
            }
            else
            {
                static_assert(sizeof(T) == 0, "JobParams: unsupported value type");
            }
        }

    public:
        /**
         * @brief Установить параметр.
         * @param key Ключ параметра (например, "excel_path").
         * @param value Значение параметра (например, "C:/spec.xls").
         */
        void set(std::string_view key, std::string_view value)
        {
            m_params.emplace(key, value);
        }

        /**
         * @brief Получить значение параметра по ключу.
         * @param key Ключ параметра.
         * @return Значение параметра в виде строки.
         * @throws std::runtime_error Если параметр с таким ключом не найден.
         */
        std::string get(std::string_view key) const
        {
            auto it{ m_params.find(key) };
            if(it == m_params.end())
            {
                throw std::runtime_error(std::format("Key [{}] is not found", key));
            }

            return it->second;
        }

        /**
         * @brief Проверить наличие параметра.
         * @param key Ключ параметра.
         * @return true, если параметр существует, иначе false.
         */
        bool has(std::string_view key) const
        {
            return m_params.find(key) != m_params.end();
        }

        template<typename T>
        T getOr(std::string_view key, T defaultValue) const
        {
            const auto it{ m_params.find(key) };
            if(it == m_params.end())
            {
                return defaultValue;
            }

            return parseValue<T>(it->second, std::move(defaultValue));
        }
    };
} // end namespace


#endif // JOBPARAMS_H
