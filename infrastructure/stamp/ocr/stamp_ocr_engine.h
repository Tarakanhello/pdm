#ifndef STAMP_OCR_ENGINE_H
#define STAMP_OCR_ENGINE_H

#include <memory>
#include <vector>

#include <opencv2/core/mat.hpp>

#include "stamp_text_box.h"
#include "stamp_text_detector.h"
#include "stamp_text_recognizer.h"

namespace pdm::infrastructure::stamp
{

/**
 * @brief Обёртка над парой TextDetector + TextRecognizer.
 *
 * @details Инкапсулирует стандартный сценарий «прочитать весь текст с картинки»:
 * DBNet находит области, CRNN распознаёт в них строки. Оба класса живут
 * ровно столько же, сколько OcrEngine, и переиспользуются между вызовами
 * run() — модели не перезагружаются.
 *
 * Доступ к recognizer() нужен тем потребителям, которым нужно только
 * распознавание заранее вырезанных областей (например, ячеек «Лист/Листов»),
 * без детекции DBNet.
 */
class OcrEngine final
{
private:
    std::unique_ptr<TextDetector> m_detector;
    std::unique_ptr<TextRecognizer> m_recognizer;

public:
    /**
     * @param detector   Детектор DBNet (владеет им через unique_ptr).
     * @param recognizer Распознаватель CRNN (владеет им через unique_ptr).
     */
    OcrEngine(std::unique_ptr<TextDetector> detector,
              std::unique_ptr<TextRecognizer> recognizer);

    OcrEngine(const OcrEngine&) = delete;
    OcrEngine(OcrEngine&&) = delete;
    OcrEngine& operator=(const OcrEngine&) = delete;
    OcrEngine& operator=(OcrEngine&&) = delete;

    /**
     * @brief Полный проход: детекция областей + распознавание текста в них.
     *
     * @param bgrMat Изображение штампа в формате BGR (`CV_8UC3`).
     * @return Вектор TextBox с заполненным полем `text` или пустой вектор,
     *         если детектор не нашёл ни одной области.
     */
    std::vector<TextBox> run(const cv::Mat& bgrMat);

    /** @brief Доступ к распознавателю для прямого распознавания вырезанных ячеек. */
    TextRecognizer& recognizer() noexcept { return *m_recognizer; }
    const TextRecognizer& recognizer() const noexcept { return *m_recognizer; }
    void recognize(const cv::Mat& bgrMat, std::vector<stamp::TextBox>& boxes) const;

    /** @brief Доступ к детектору (например, для отладки или кастомных сценариев). */
    TextDetector& detector() noexcept { return *m_detector; }
    const TextDetector& detector() const noexcept { return *m_detector; }
    std::vector<stamp::TextBox> detect(const cv::Mat& bgrMat) const;


    /** @brief true, если оба компонента инициализированы и готовы к работе. */
    bool isReady() const noexcept;
};

} // end namespace pdm::infrastructure::stamp


#endif // STAMP_OCR_ENGINE_H
