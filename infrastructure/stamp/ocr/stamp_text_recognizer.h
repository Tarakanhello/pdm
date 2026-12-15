#ifndef STAMP_TEXT_RECOGNIZER_H
#define STAMP_TEXT_RECOGNIZER_H

#include <memory>
#include <vector>
#include <utility>

#include <opencv2/dnn.hpp>
#include <opencv2/core/mat.hpp>

#include "stamp_text_box.h"


namespace pdm::infrastructure::stamp
{

class TextRecognizer final
{
private:
    std::unique_ptr<cv::dnn::Net> m_recNet; ///< Нейросеть распознавания символов в текстовых строках (CRNN/SVTR).
    std::vector<std::string> m_keys;        ///< Словарь символов для декодирования CTC-выхода модели.

    // Защитные отступы (в пикселях) при вырезке текстовой строки перед распознаванием:
    // большой отступ слева компенсирует тесную обрезку первой заглавной буквы ("Б", "О", "Щ") детектором DBNet
    int m_cropPadLeftPx{ 10 };   ///< Запас слева от найденного бокса (в пикселях).
    int m_cropPadRightPx{ 16 };  ///< Запас справа от найденного бокса (в пикселях).
    int m_cropPadTopPx{ 4 };     ///< Запас сверху над строкой (в пикселях).
    int m_cropPadBottomPx{ 4 };  ///< Запас снизу под строкой (в пикселях).

    // Параметры предобработки и тензора для модели распознавания текста PP-OCRv5 (rec.onnx)
    int m_recInputHeight{ 48 };            ///< Фиксированная высота входного тензора (1x3x48x640).
    int m_recMaxWidth{ 640 };              ///< Максимальная ширина входного тензора (1x3x48x640).
    int m_recMinWidth{ 8 };                ///< Минимальная ширина строки после масштабирования (защита узких цифр).
    unsigned char m_recPadGrayValue{ 128 };///< Нейтральный серый цвет (128 -> ~0.0 после нормализации) для правого поля.
    cv::Scalar m_recNormMean{ 0.5, 0.5, 0.5 }; ///< Среднее значение для симметричной нормализации [-1..1] в PP-OCRv5.
    cv::Scalar m_recNormStd{ 0.5, 0.5, 0.5 };  ///< Стандартное отклонение для симметричной нормализации в PP-OCRv5.
    int m_recOutputMinDims{ 3 };           ///< Ожидаемое число измерений выходного тензора [Batch, SeqLen, NumClasses].
    int m_ctcBlankIndex{ 0 };              ///< Индекс служебного blank-токена ("#") в словаре CTC.

    double m_pixelScale{ 1.0 / 255.0 };

public:
    explicit TextRecognizer(std::unique_ptr<cv::dnn::Net> recNet,
                            std::vector<std::string> keys,
                            int cropPadLeftPx = 10,
                            int cropPadRightPx = 16,
                            int cropPadTopPx = 4,
                            int cropPadBottomPx = 4,
                            int recInputHeight = 48,
                            int recMaxWidth = 640,
                            int recMinWidth = 8,
                            unsigned char recPadGrayValue = 128,
                            const cv::Scalar& recNormMean = { 0.5, 0.5, 0.5 },
                            const cv::Scalar& recNormStd = { 0.5, 0.5, 0.5 },
                            int recOutputMinDims = 3,
                            int ctcBlankIndex = 0,
                            double pixelScale = 1.0 / 255.0)
        : m_recNet{ std::move(recNet) }
        , m_keys{ std::move(keys) }
        , m_cropPadLeftPx{ cropPadLeftPx }
        , m_cropPadRightPx{ cropPadRightPx }
        , m_cropPadTopPx{ cropPadTopPx }
        , m_cropPadBottomPx{ cropPadBottomPx }
        , m_recInputHeight{ recInputHeight }
        , m_recMaxWidth{ recMaxWidth }
        , m_recMinWidth{ recMinWidth }
        , m_recPadGrayValue{ recPadGrayValue }
        , m_recNormMean{ recNormMean }
        , m_recNormStd{ recNormStd }
        , m_recOutputMinDims{ recOutputMinDims }
        , m_ctcBlankIndex{ ctcBlankIndex }
        , m_pixelScale{ pixelScale }
    {}
    /**
     * @brief Распознаёт текст внутри каждого обнаруженного текстового блока штампа.
     *
     * @details Для каждого бокса вырезает фрагмент строки с защитными отступами,
     * выполняет инференс нейросети распознавания и записывает результат в поле `text`.
     *
     * @param bgrMat Подготовленное изображение штампа в формате BGR (`CV_8UC3`).
     * @param boxes Вектор текстовых блоков с координатами рамок для заполнения распознанным текстом.
     */
    void recognizeTextBoxes(const cv::Mat& bgrMat, std::vector<stamp::TextBox>& boxes) const;

    /**
     * @brief Выполняет распознавание текста на произвольном вырезанном фрагменте изображения.
     * @param crop Вырезанное изображение строки или ячейки таблицы.
     * @return Распознанная строка текста.
     */
    std::string recognizeCrop(const cv::Mat& crop) const;

    bool isReady() const noexcept { return m_recNet != nullptr && !m_recNet->empty() && !m_keys.empty(); }

    void check() const { if(!isReady()) throw std::runtime_error("pdm::infrastructure::stamp::TextRecognizer: m_recNet or m_keys are empty");}

private:
    /**
     * @brief Вырезает фрагмент изображения по ограничивающему прямоугольнику с защитными отступами.
     * @param src Исходное изображение штампа.
     * @param box Координаты вершин текстового блока.
     * @return Вырезанное изображение текстовой строки.
     */
    cv::Mat getCropImage(const cv::Mat& src, const std::vector<cv::Point2f>& box) const;

    /**
     * @brief Масштабирует фрагмент текстовой строки с сохранением пропорций и формирует входной 4D-тензор для `rec.onnx`.
     * @param crop Вырезанное изображение текстовой строки в формате BGR (`CV_8UC3`).
     * @return 4D-тензор в формате NCHW (`1x3x48x640`) с нормализацией в диапазон `[-1.0..1.0]`.
     */
    cv::Mat prepareRecBlob(const cv::Mat& crop) const;

    /**
     * @brief Выполняет жадное CTC-декодирование выходного тензора нейросети распознавания в строку текста.
     * @param recOut Выходной 3D-тензор модели `rec.onnx` размерности `[1, SeqLen, NumClasses]`.
     * @return Декодированная строка текста.
     */
    std::string decodeCtcOutput(const cv::Mat& recOut) const;
};

} // end namespace pdm::infrastructure::stamp

#endif // STAMP_TEXT_RECOGNIZER_H
