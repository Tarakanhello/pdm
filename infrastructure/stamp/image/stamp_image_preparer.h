#ifndef STAMP_IMAGE_PREPARER_H
#define STAMP_IMAGE_PREPARER_H

#include <filesystem>
#include <optional>
#include <memory>
#include <utility>

#include <opencv2/core/mat.hpp>
#include <opencv2/imgproc.hpp>

#include "image.h"
#include "stamp_corner_detector.h"

namespace pdm::infrastructure::stamp
{

class StampImagePreparer final
{
private:
    using PreparedStamp = std::pair<cv::Mat, cv::Point2f>;
private:
    std::unique_ptr<StampCornerDetector> m_cornerDetector{ nullptr };
    std::optional<std::filesystem::path> m_debugDir{ std::nullopt };

    double m_referenceDpi{ 300.0 };
    double m_cropExpansion{ 1.3 };

    // Геометрия вырезки области основной надписи (правый нижний угол чертежа)
    int m_offsetX{ 5 };
    int m_offsetY{ 5 };
    int m_cropW{ 1100 };
    int m_cropH{ 515 };

    // Параметры адаптивного выравнивания контраста (CLAHE) для тусклых сканов
    double m_claheClipLimit{ 2.0 };
    int m_claheGridSize{ 8 };

    cv::Mat loadGrayImage(const Image& img) const;
    void saveStampDebugImage(const std::filesystem::path& debugDir,
                             const std::filesystem::path& imagePath,
                             const cv::Mat& fullGray,
                             const cv::Rect& cropRect,
                             const std::optional<cv::Point>& corner) const;

public:
    StampImagePreparer() = default;
    explicit StampImagePreparer(std::unique_ptr<StampCornerDetector> cornerDetector,
                                const std::filesystem::path& debugDir = "",
                                double referenceDpi = 300.0,
                                double cropExpansion = 1.3,
                                int offsetX = 5,
                                int offsetY = 5,
                                int cropW = 1100,
                                int cropH = 515,
                                double claheClipLimit = 2.0,
                                int claheGridSize = 8)
        : m_cornerDetector{ std::move(cornerDetector) }
        , m_debugDir{ debugDir.empty() ? std::optional<std::filesystem::path>{ std::nullopt } : debugDir }
        , m_referenceDpi{ referenceDpi }
        , m_cropExpansion{ cropExpansion }
        , m_offsetX{ offsetX }
        , m_offsetY{ offsetY }
        , m_cropW{ cropW }
        , m_cropH{ cropH }
        , m_claheClipLimit{ claheClipLimit }
        , m_claheGridSize{ claheGridSize }
    {}

    StampImagePreparer(const StampImagePreparer&) = delete;
    StampImagePreparer(StampImagePreparer&&) = delete;
    StampImagePreparer operator=(const StampImagePreparer&) = delete;
    StampImagePreparer operator=(StampImagePreparer&&) = delete;

    /**
     * Подготовка исходного скана к дальнейшему анализу.
     * Порядок этапов: загрузка серого изображения -> поиск угла штампа ->
     * чтение DPI -> расчёт и вырезание ROI -> перенос координат угла в ROI ->
     * нормализация размера -> улучшение контраста/сглаживание -> перевод в BGR.
     * Возвращаемый bottomRightCorner уже задан относительно bgrMat, а не полного скана.
     */
    /**
     * @brief Загружает изображение чертежа, вырезает область штампа и конвертирует её в BGR-матрицу OpenCV.
     * @param imagePath Путь к файлу изображения.
     * @return 3-канальная матрица `cv::Mat` (формат `CV_8UC3`, BGR) или пустая матрица при ошибке данных.
     */
    PreparedStamp getStampImage(const std::filesystem::path& imagePath) const;
};







} // end namespace pdm::infrastructure::stamp
#endif // STAMP_IMAGE_PREPARER_H
