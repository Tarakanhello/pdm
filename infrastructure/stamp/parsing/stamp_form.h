#ifndef STAMP_FORM_H
#define STAMP_FORM_H

namespace pdm::infrastructure::stamp::parsing
{

/**
 * @brief Тип формы основной надписи по ГОСТ 2.104.
 */
enum class StampFormType
{
    Form1,  ///< Чертежи и схемы (высота 55 мм, номер в верхней строке).
    Form2,  ///< Первый лист спецификации и текстовых документов (высота 40 мм).
    Form2a  ///< Последующие листы чертежей и текстовых документов (высота 15 мм, без наименования).
};

// Пороги расстояния от Y децимального номера до нижней линии рамки (corner.y - numPos.y)
constexpr float kForm2aMaxDistFromBottomPx{ 210.0f };  ///< Форма 2а (высота 15 мм, dist ≈ 160..200 px).
constexpr float kForm2MaxDistFromBottomPx{ 390.0f };   ///< Форма 2 (высота 40 мм, dist ≈ 297..367 px).

/**
 * @brief Определяет форму основной надписи по положению децимального номера относительно нижнего угла рамки.
 * @param numY Координата Y верхней границы блока децимального номера.
 * @param cornerY Координата Y правого нижнего угла рамки штампа.
 * @return Определённая форма основной надписи: Form1, Form2 или Form2a.
 */
inline StampFormType detectStampForm(float numY, float cornerY)
{
    /**
     * Определение формы по вертикальному расстоянию от номера до нижнего угла рамки.
     * Это не отдельное распознавание изображения: метод классифицирует компоновку
     * штампа по уже найденным координатам и выбирает дальнейшие правила извлечения.
     */
    const float distFromBottom{ cornerY - numY };

    if(distFromBottom <= kForm2aMaxDistFromBottomPx)
    {
        return StampFormType::Form2a;
    }

    if(distFromBottom <= kForm2MaxDistFromBottomPx)
    {
        return StampFormType::Form2;
    }

    return StampFormType::Form1;
}


} // end namespace pdm::infrastructure::stamp::parsing

#endif // STAMP_FORM_H
