#ifndef STAMP_TEXT_DETECTOR_H
#define STAMP_TEXT_DETECTOR_H

#include <memory>
#include <vector>
#include <utility>

#include <opencv2/core/mat.hpp>
#include <opencv2/core/utils/logger.hpp>
#include <opencv2/dnn.hpp>

#include "stamp_text_box.h"


namespace pdm::infrastructure::stamp
{

class TextDetector final
{
private:
    std::unique_ptr<cv::dnn::Net> m_detNet;                  ///< Нейросеть детектора текстовых областей (DBNet).

    // Фиксированные размеры входных тензоров ONNX-моделей (PaddleOCR)
    int m_detInputWidth{ 1024 };   ///< Ширина входа детектора det.onnx (1x3x1024x1024).
    int m_detInputHeight{ 1024 };  ///< Высота входа детектора det.onnx (1x3x1024x1024).

    // Стандартные коэффициенты нормализации ImageNet (R, G, B), заданные в конфиге
    // оператора NormalizeImage для детектора PP-OCRv4 (PaddleOCR / RapidOCR)
    double m_pixelScale{ 1.0 / 255.0 };
    cv::Scalar m_imageNetMean{ 0.485, 0.456, 0.406 };
    cv::Scalar m_imageNetStd{ 0.229, 0.224, 0.225 };

    // Параметры постобработки детектора DBNet (стандартные значения PaddleOCR / RapidOCR)
    float m_dbBoxThresh{ 0.3f };           ///< Порог бинаризации карты вероятностей (0.0..1.0).
    float m_dbBoxScoreThresh{ 0.5f };      ///< Минимальная средняя уверенность контура для отсева шума.
    float m_dbUnclipRatio{ 1.65f };         ///< Коэффициент расширения сжатого контура DBNet наружу.
    float m_minRawBoxSizePx{ 3.0f };       ///< Минимальная сторона контура до расширения (в пикселях 1024x1024).
    float m_minUnclippedBoxSizePx{ 5.0f }; ///< Минимальная сторона рамки после расширения.
    float m_sameLineThresholdPx{ 12.0f };  ///< Допуск по оси Y для сортировки слов в пределах одной строки.
    constexpr static std::size_t m_minContourPoints{ 4 };        ///< Минимум 4 вершины для образования прямоугольной рамки текста.

public:
    explicit TextDetector(std::unique_ptr<cv::dnn::Net> detNet,
                          int detInputWidth = 1024,
                          int detInputHeight = 1024,
                          double pixelScale = 1.0 / 255.0,
                          const cv::Scalar& imageNetMean = { 0.485, 0.456, 0.406 },
                          const cv::Scalar& imageNetStd = { 0.229, 0.224, 0.225 },
                          float dbBoxThresh = 0.3f,
                          float dbBoxScoreThresh = 0.5f,
                          float dbUnclipRatio = 1.65f,
                          float minRawBoxSizePx = 3.0f,
                          float minUnclippedBoxSizePx = 5.0f,
                          float sameLineThresholdPx = 12.0f)
        : m_detNet{ std::move(detNet) }
        , m_detInputWidth{ detInputWidth }
        , m_detInputHeight{ detInputHeight }
        , m_pixelScale{ pixelScale }
        , m_imageNetMean{ imageNetMean }
        , m_imageNetStd{ imageNetStd }
        , m_dbBoxThresh{ dbBoxThresh }
        , m_dbBoxScoreThresh{ dbBoxScoreThresh }
        , m_dbUnclipRatio{ dbUnclipRatio }
        , m_minRawBoxSizePx{ minRawBoxSizePx }
        , m_minUnclippedBoxSizePx{ minUnclippedBoxSizePx }
        , m_sameLineThresholdPx{ sameLineThresholdPx }
    {}

    /**
     * @brief Запускает нейросеть-детектор (DBNet) на подготовленном штампе и возвращает координаты текстовых блоков.
     * @param bgrMat Изображение штампа в формате BGR (`CV_8UC3`).
     * @return Вектор найденных текстовых боксов в координатах исходного `bgrMat` или пустой вектор при ошибке.
     */
    std::vector<TextBox> detectTextBoxes(const cv::Mat& bgrMat) const;

    bool isReady() const noexcept { return m_detNet != nullptr && !m_detNet->empty(); }

    void check() const { if(!isReady()) throw std::runtime_error("pdm::infrastructure::stamp::TextDetector: m_detNet is nullptr"); }

private:
    /**
     * @brief Находит текстовые блоки на карте вероятностей, полученной от детектора.
     * @param probMap Карта вероятностей текста (одноканальная матрица `CV_32FC1`).
     * @param scaleX Коэффициент масштабирования координат по оси X к исходному кропу.
     * @param scaleY Коэффициент масштабирования координат по оси Y к исходному кропу.
     * @return Отсортированный сверху вниз и слева направо список текстовых блоков.
     */
    std::vector<TextBox> findTextBoxes(const cv::Mat& probMap, float scaleX, float scaleY) const;

    /**
     * @brief Преобразует отдельный контур с карты вероятностей в текстовый блок, если он проходит пороги качества.
     * @param contour Замкнутый контур, найденный на бинарной маске.
     * @param probMap Исходная карта вероятностей текста (`CV_32FC1`).
     * @param scaleX Коэффициент масштабирования по оси X.
     * @param scaleY Коэффициент масштабирования по оси Y.
     * @return Готовый `TextBox` в координатах штампа или `std::nullopt`, если контур отфильтрован как шум.
     */
    std::optional<TextBox> contourToTextBox(const std::vector<cv::Point>& contour,
                                            const cv::Mat& probMap,
                                            float scaleX, float scaleY) const ;

    /**
     * @brief Расширяет контур текстового блока наружу для компенсации сжатия при обучении DBNet.
     * @param box Исходные координаты вершин полигона.
     * @return Вектор координат расширенного полигона.
     */
    std::vector<cv::Point2f> unclipBox(const std::vector<cv::Point2f>& box) const;

    /**
     * @brief Упорядочивает 4 точки прямоугольника по часовой стрелке начиная с левого верхнего угла.
     * @param pts Неотсортированный набор из 4 точек.
     * @return Упорядоченный вектор точек: левый-верхний, правый-верхний, правый-нижний, левый-нижний.
     */
    static std::vector<cv::Point2f> orderPointsClockwise(std::vector<cv::Point2f> pts);
};

} // end namespace pdm::infrastructure::stamp

#endif // STAMP_TEXT_DETECTOR_H
