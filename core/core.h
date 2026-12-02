#ifndef CORE_H
#define CORE_H

#include <memory>
#include <vector>
#include <string>
#include <string_view>
#include <unordered_map>

#include "imodule.h"
#include "job_context.h"
#include "job_params.h"

#include "diagnostic/logger.h"

namespace pdm
{
    /**
     * @brief Ядро системы (оркестратор).
     *
     * Отвечает за регистрацию модулей и их запуск. Ядро ничего не знает
     * о внутреннем устройстве конкретных модулей (rename, ocr и т.д.),
     * оно работает только через интерфейс IModule.
     * Это обеспечивает слабую связанность (loose coupling) и позволяет
     * легко расширять систему новыми модулями.
     */
    class Core final
    {
        shared::diagnostic::Logger& m_logger{ shared::diagnostic::Logger::instance() };

        /**
         * @brief Реестр (хранилище) всех зарегистрированных модулей.
         *
         * Используется std::unordered_map для быстрого поиска модуля по его ID
         * за константное время O(1). Ключом является enum class ID модуля,
         * значением — умный указатель unique_ptr, который владеет модулем.
         */
        std::unordered_map<shared::ModuleId, std::unique_ptr<shared::IModule>> m_modules;

    public:
        Core() = default;
        ~Core() = default;

        /**
         * @brief Зарегистрировать новый модуль в ядре.
         *
         * Ядро забирает модуль себе во владение (передается unique_ptr).
         * Если модуль с таким же ID уже зарегистрирован, выводится предупреждение
         * и новый модуль не добавляется (защита от дубликатов).
         *
         * @param module Умный указатель на модуль, реализующий интерфейс IModule.
         */
        void addModule(std::unique_ptr<shared::IModule> module);

        /**
         * @brief Запустить зарегистрированный модуль по его имени.
         *
         * Выполняет парсинг строки в ModuleId, затем ищет модуль в реестре.
         * Если модуль найден, вызывается его метод execute() с переданными параметрами.
         *
         * @param moduleName Строковый идентификатор модуля (например, "rename").
         * @param params Набор параметров (JobParams), передаваемых модулю.
         */
        void runModule(std::string_view moduleName,
                       const shared::JobParams& params,
                       const shared::JobContext& context = {});

    };

}

#endif // CORE_H
