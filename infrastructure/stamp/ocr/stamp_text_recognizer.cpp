#include "stamp_text_recognizer.h"

#include <format>

#include <opencv2/imgproc.hpp>

#include "diagnostic/logger.h"

namespace pdm::infrastructure::stamp
{

/**
 * Второй нейросетевой этап для уже найденных областей.
 * Для каждого stamp::TextBox вырезается изображение строки, после чего recognizeCrop()
 * запускает rec.onnx и декодирует последовательность символов. Результат
 * записывается непосредственно в boxes[i].text; координаты и score сохраняются.
 */
void TextRecognizer::recognizeTextBoxes(const cv::Mat& bgrMat, std::vector<stamp::TextBox>& boxes) const
{
    shared::diagnostic::Logger::instance().debug("[OpenCV-DNN] DETECTED BLOCKS (x, y):\n");

    if(boxes.empty())
    {
        shared::diagnostic::Logger::instance().info("TextRecognizer::recognizeTextBoxes: boxes are empty\n");
    }

    // Проходим по всем найденным рамкам: вырезаем каждую строку и прогоняем через модель распознавания
    for(auto& tb : boxes)
    {
        const cv::Mat crop{ getCropImage(bgrMat, tb.box) };
        tb.text = recognizeCrop(crop);

        // Логируем координаты (x, y) и распознанный текст для отладки пространственной привязки граф
        if(!tb.text.empty())
        {
            shared::diagnostic::Logger::instance().debug(std::format("  ({}, {}): {}\n", static_cast<int>(tb.box.front().x),
                                       static_cast<int>(tb.box.front().y),
                                       tb.text));
        }
    }

    shared::diagnostic::Logger::instance().debug("-------------------\n");
}




cv::Mat TextRecognizer::getCropImage(const cv::Mat& src, const std::vector<cv::Point2f>& box) const
{
    cv::Rect rect{ cv::boundingRect(box) };

    // Для широких блоков в верхней половине штампа (децимальный номер) даём увеличенный запас справа (36 px),
    // чтобы не обрезать тонкие литеры исполнения ("Г", "А", "Б") или код документа ("СБ") на краю бокса DBNet
    const int padRight{ (rect.width > 220 && rect.y < 280) ? 36 : m_cropPadRightPx };

    int x1{ std::max(0, rect.x - m_cropPadLeftPx) };
    int y1{ std::max(0, rect.y - m_cropPadTopPx) };
    int x2{ std::min(src.cols, rect.x + rect.width + padRight) };
    int y2{ std::min(src.rows, rect.y + rect.height + m_cropPadBottomPx) };

    if(x2 <= x1 || y2 <= y1)
    {
        return {};
    }

    return src(cv::Rect(x1, y1, x2 - x1, y2 - y1)).clone();
}




std::string TextRecognizer::recognizeCrop(const cv::Mat& crop) const
{
    check();

    if(crop.empty() || crop.rows <= 0 || crop.cols <= 0)
    {
        return "";
    }

    // Подготавливаем тензор, запускаем инференс распознавателя и декодируем CTC-последовательность в текст
    const cv::Mat recBlob{ prepareRecBlob(crop) };
    m_recNet->setInput(recBlob);
    const cv::Mat recOut{ m_recNet->forward() };

    return decodeCtcOutput(recOut);
}




cv::Mat TextRecognizer::prepareRecBlob(const cv::Mat& crop) const
{
    // 1. Вычисляем ширину с сохранением пропорций текста (высота всегда фиксирована — 48 px)
    const float aspectRatio{ static_cast<float>(crop.cols) / static_cast<float>(crop.rows) };
    const int scaledWidth{ static_cast<int>(std::round(aspectRatio * m_recInputHeight)) };
    const int targetW{ std::clamp(scaledWidth, m_recMinWidth, m_recMaxWidth) };

    // 2. Масштабируем строку бикубической интерполяцией для сохранения чёткости мелких цифр и букв
    cv::Mat resized{};
    cv::resize(crop, resized, cv::Size(targetW, m_recInputHeight), 0, 0, cv::INTER_LINEAR);

    // 3. Дополняем кадр справа до 640 px нейтральным серым цветом (128).
    // После нормализации (128/255 - 0.5)/0.5 он даёт ~0.0, чтобы модель не галлюцинировала шум на пустом месте
    cv::Mat padded{ m_recInputHeight, m_recMaxWidth, CV_8UC3,
                   cv::Scalar(m_recPadGrayValue, m_recPadGrayValue, m_recPadGrayValue) };
    resized.copyTo(padded(cv::Rect(0, 0, targetW, m_recInputHeight)));

    // 4. Приводим пиксели из [0..255] к диапазону [-1.0..1.0] по контракту PP-OCRv5
    cv::Mat recInput{};
    padded.convertTo(recInput, CV_32FC3, m_pixelScale);
    cv::subtract(recInput, m_recNormMean, recInput);
    cv::divide(recInput, m_recNormStd, recInput);

    // 5. Упаковываем в 4D-тензор NCHW (1x3x48x640); swapRB = false, так как модель обучена на BGR
    return cv::dnn::blobFromImage(recInput, 1.0, cv::Size(), cv::Scalar(), false, false);
}




std::string TextRecognizer::decodeCtcOutput(const cv::Mat& recOut) const
{
    if(recOut.empty() || recOut.dims < m_recOutputMinDims)
    {
        return "";
    }

    // Размерности выхода: [0] = Batch (1), [1] = длина последовательности шагов (SeqLen), [2] = размер словаря (NumClasses)
    const int seqLen{ recOut.size[1] };
    const int numClasses{ recOut.size[2] };
    const float* data{ reinterpret_cast<const float*>(recOut.data) };

    std::string lineText{};
    int prevIdx{ m_ctcBlankIndex };

    // Жадное CTC-декодирование (Greedy Search):
    // на каждом временном шаге берём символ с максимальной вероятностью, отбрасываем blank-токены (индекс 0)
    // и схлопываем подряд идущие дубликаты одного и того же символа (например, "С-С-#-Б" -> "СБ")
    for(int t{ 0 }; t < seqLen; ++t)
    {
        const float* stepScores{ data + static_cast<size_t>(t) * numClasses };
        const int maxIdx{ static_cast<int>(std::max_element(stepScores, stepScores + numClasses) - stepScores) };

        if(maxIdx > m_ctcBlankIndex && maxIdx != prevIdx && maxIdx < static_cast<int>(m_keys.size()))
        {
            lineText += m_keys.at(static_cast<size_t>(maxIdx));
        }
        prevIdx = maxIdx;
    }

    return lineText;
}


} // end namespace pdm::infrastructure::stamp
