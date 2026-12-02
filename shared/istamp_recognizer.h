#ifndef ISTAMP_RECOGNIZER_H
#define ISTAMP_RECOGNIZER_H

#include <filesystem>
#include <optional>

#include "document.h"


namespace pdm::shared
{

    /**
     * @brief Интерфейс для распознавания основной надписи (штампа) на скане.
     */
    class  IStampRecognizer
    {
    public:
        virtual ~IStampRecognizer() = default;

        /**
         * @brief Распознать штамп на изображении.
         * @param imagePath Путь к файлу скана.
         * @return Структура StampData, если удалось распознать, иначе std::nullopt.
         */
        virtual std::optional<Document> recognize(const std::filesystem::path& imagePath) = 0;

        /// Базовая папка (обычно scansFolder). Если saveStamp/saveLines == true,
        /// адаптер сам создаст в ней подпапки debug_stamp / debug_lines.
        /// Базовая реализация — no-op, чтобы MockStampRecognizer не менялся.
        virtual void setDebugOutput(const std::filesystem::path& /*baseDir*/,
                                    bool /*saveStamp*/ = false,
                                    bool /*saveLines*/ = false)
        {}
    };

} // end namespace pdm::shared

#endif // ISTAMP_RECOGNIZER_H
