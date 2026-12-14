#ifndef STAMP_TEXT_BOX_H
#define STAMP_TEXT_BOX_H

#include <string>
#include <vector>

#include <opencv2/core/types.hpp>

namespace pdm::infrastructure::stamp
{

    /**
     * @brief Описывает обнаруженный текстовый блок в области штампа.
     */
    struct TextBox
    {
        std::vector<cv::Point2f> box;   ///< Четыре вершины ограничивающего прямоугольника (по часовой стрелке).
        float score{ 0.0f };            ///< Средняя уверенность детектора для данного контура.
        std::string text;               ///< Распознанный текст внутри блока.
    };

} // namespace pdm::infrastructure::stamp
#endif // STAMP_TEXT_BOX_H
