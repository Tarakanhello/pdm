#ifndef STAMP_DECIMAL_NUMBER_PARSER_H
#define STAMP_DECIMAL_NUMBER_PARSER_H

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <opencv2/core/types.hpp>

#include "document.h"
#include "stamp_text_box.h"


namespace pdm::infrastructure::stamp::parsing
{

class DecimalNumberParser final
{
private:
    std::span<const std::pair<std::string_view, std::string_view>> m_nameLatinToCyrillic;
    std::span<const std::pair<std::string_view, pdm::shared::DocumentTypeCode>> m_trailingDocCodes;

    // Геометрические пороги поиска полей относительно правого нижнего угла рамки штампа (corner)
    // В нормализованном кропе 1150x650 (с kCropExpansion = 1.3) масштаб составляет ~4.53 px/мм по ГОСТ 2.104:
    // полная ширина штампа (185 мм) ≈ 840 px, высота Формы 1 (55 мм) ≈ 250 px, Формы 2 (40 мм) ≈ 180 px, Формы 2а (15 мм) ≈ 70 px.
    // Геометрические пороги поиска полей относительно правого нижнего угла рамки штампа (corner)
    float m_stampTotalWidthPx{ 1100.0f };         ///< Полная ширина штампа 185 мм влево от corner.x (захватывает x=66 на Data005).
    float m_stampMaxHeightPx{ 560.0f };           ///< Максимальная высота штампа вверх от нижнего угла.
    float m_form2aRightColWidthPx{ 115.0f };      ///< Ширина ячейки «Лист» 10 мм справа на Форме 2а.

    // Параметры разбора децимального номера по ЕСКД (формат XXX.XX.XX.XX.XXX)
    std::ptrdiff_t m_minDecimalDots{ 3 };       ///< Минимум 3 точки для признания строки кандидатом в номер.
    std::size_t m_lastDecimalDotIndex{ 4 };     ///< Номер 4-й точки, после которой идут последние 3 цифры.
    std::size_t m_lastGroupDigitsCount{ 3 };    ///< Количество цифр в последней группе децимального номера.
    std::size_t m_standardDecimalDigits{ 12 };  ///< Стандартное количество цифр в децимальном номере ЕСКД.

public:
    DecimalNumberParser(std::span<const std::pair<std::string_view, std::string_view>> nameLatinToCyrillic,
                        std::span<const std::pair<std::string_view, shared::DocumentTypeCode>> trailingDocCodes,
                        float stampTotalWidthPx = 1100.0f,
                        float stampMaxHeightPx = 560.0f,
                        float form2aRightColWidthPx = 115.0f,
                        std::ptrdiff_t minDecimalDots = 3,
                        std::size_t lastDecimalDotIndex = 4,
                        std::size_t lastGroupDigitsCount = 3,
                        std::size_t standardDecimalDigits = 12)
        : m_nameLatinToCyrillic{ nameLatinToCyrillic }
        , m_trailingDocCodes{ trailingDocCodes }
        , m_stampTotalWidthPx{ stampTotalWidthPx }
        , m_stampMaxHeightPx{ stampMaxHeightPx }
        , m_form2aRightColWidthPx{ form2aRightColWidthPx }
        , m_minDecimalDots{ minDecimalDots }
        , m_lastDecimalDotIndex{ lastDecimalDotIndex }
        , m_lastGroupDigitsCount{ lastGroupDigitsCount }
        , m_standardDecimalDigits{ standardDecimalDigits }
    {}

    DecimalNumberParser(const DecimalNumberParser&) = delete;
    DecimalNumberParser(DecimalNumberParser&&) = delete;
    DecimalNumberParser& operator=(const DecimalNumberParser&) = delete;
    DecimalNumberParser& operator=(DecimalNumberParser&&) = delete;

    struct ParsedNumber
    {
        std::string number;
        shared::DocumentTypeCode code{ shared::DocumentTypeCode::Unknown };
    };

    /**
     * @brief Извлекает децимальный номер и код документа из распознанной строки.
     * @param rawText Исходная строка из блока децимального номера.
     * @return Структура `ParsedNumber` с очищенным номером и кодом документа.
     */
    ParsedNumber parse(const std::string& rawText) const;

    /**
     * @brief Находит основной децимальный номер документа и заполняет поля `number` и `code` в `doc`.
     *
     * @details Если на скане обнаружено несколько обозначений (например, графа «Первичное применение»
     * вверху рамки и основная надпись внизу), выбирается самый нижний блок с наибольшей координатой Y.
     *
     * @param boxes Список распознанных текстовых блоков штампа.
     * @param corner Координаты правого нижнего угла рамки штампа.
     * @param doc Заполняемая структура документа.
     * @return Координаты левого верхнего угла блока номера (`cv::Point2f`) или `std::nullopt`, если номер не найден.
     */
    std::optional<cv::Point2f> locate(const std::vector<TextBox>& boxes,
                                      const cv::Point2f& corner,
                                      shared::Document& doc) const;

private:
    /**
     * @brief Нормализует разделители и исправляет OCR-искажения цифр в цифровой части децимального номера.
     * @param rawText Исходная строка блока децимального номера.
     * @return Строка с исправленными точками и цифрами до конца 5-й группы включительно.
     */
    std::string fixDecimalDigitArtifacts(const std::string& rawText) const;

    /**
     * @brief Извлекает и удаляет код документа (СБ, ТУ и др.) с конца хвостовой части обозначения.
     * @param tail Изменяемый остаток строки после 12-значного децимального номера.
     * @return Определённый код документа или `DocumentTypeCode::Unknown`.
     */
    shared::DocumentTypeCode extractTrailingDocCode(std::string& tail) const;



};

} // end namespace pdm::infrastructure::stamp::parsing


#endif // STAMP_DECIMAL_NUMBER_PARSER_H
