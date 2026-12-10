#include "stamp_corner_detector.h"

#include <format>

#include "diagnostic/logger.h"
#include "mat_image_writer.h"
#include "stamp_image_preparer.h"

namespace pdm::infrastructure::stamp
{

/**
 * Подготовка исходного скана к дальнейшему анализу.
 * Порядок этапов: загрузка серого изображения -> поиск угла штампа ->
 * чтение DPI -> расчёт и вырезание ROI -> перенос координат угла в ROI ->
 * нормализация размера -> улучшение контраста/сглаживание -> перевод в BGR.
 * Возвращаемый bottomRightCorner уже задан относительно bgrMat, а не полного скана.
 */
StampImagePreparer::PreperedStamp
    StampImagePreparer::getStampImage(const std::filesystem::path& imagePath) const
{
    Image image{ imagePath };

    const cv::Mat fullGray{ loadGrayImage(image) };

    if(fullGray.empty())
    {
        return {};
    }

    double scaleX{ 1.0 };
    double scaleY{ 1.0 };

    if(image.dpiX().has_value() && image.dpiY().has_value())
    {
        scaleX = *image.dpiX() / m_referenceDpi;
        scaleY = *image.dpiY() / m_referenceDpi;
    }

    const auto cornerOpt{ m_cornerDetector ? m_cornerDetector->findRightCornerOfStamp(fullGray, imagePath.filename())
                                           : std::optional<cv::Point>{ std::nullopt } };

    const int cropW{ std::max(1, cvRound(m_cropW * scaleX * m_cropExpansion)) };
    const int cropH{ std::max(1, cvRound(m_cropH * scaleY * m_cropExpansion)) };
    const int offsetX{ std::max(0, cvRound(m_offsetX * scaleX)) };
    const int offsetY{ std::max(0, cvRound(m_offsetY * scaleY)) };

    const int scanW{ fullGray.cols };
    const int scanH{ fullGray.rows };
    int cropX{ std::max(0, scanW - offsetX - cropW) };
    int cropY{ std::max(0, scanH - offsetY - cropH) };

    cv::Point rawCorner{ scanW - offsetX, scanH - offsetY };
    if(cornerOpt.has_value())
    {
        rawCorner = *cornerOpt;
        cropX = std::clamp(cornerOpt->x - cropW, 0, std::max(0, scanW - cropW));
        cropY = std::clamp(cornerOpt->y - cropH, 0, std::max(0, scanH - cropH));
    }
    else
    {
        shared::diagnostic::Logger::instance().warning(std::format("[OpenCV-DNN] Stamp frame corner not found, using fallback crop for: {}\n", imagePath.filename().string()));
    }

    const int safeW{ std::min(cropW, scanW - cropX) };
    const int safeH{ std::min(cropH, scanH - cropY) };
    cv::Mat grayCrop{ fullGray(cv::Rect(cropX, cropY, safeW, safeH)).clone() };

    // Переводим координаты правого нижнего угла рамки из полного скана в нормализованный кроп (kCropW x kCropH)
    const float normScaleX{ static_cast<float>(m_cropW) / static_cast<float>(std::max(1, safeW)) };
    const float normScaleY{ static_cast<float>(m_cropH) / static_cast<float>(std::max(1, safeH)) };
    const cv::Point2f cornerInCrop{
        std::clamp((rawCorner.x - cropX) * normScaleX, 0.0f, static_cast<float>(m_cropW - 1)),
        std::clamp((rawCorner.y - cropY) * normScaleY, 0.0f, static_cast<float>(m_cropH - 1))
    };

    if(grayCrop.cols != m_cropW || grayCrop.rows != m_cropH)
    {
        cv::resize(grayCrop, grayCrop, cv::Size(m_cropW, m_cropH), 0.0, 0.0,
                   (scaleX > 1.0 || scaleY > 1.0) ? cv::INTER_AREA : cv::INTER_CUBIC);
    }

    cv::Scalar meanVal, stdDevVal;
    cv::meanStdDev(grayCrop, meanVal, stdDevVal);

    cv::Mat processed{};
    if(stdDevVal[0] > 75.0)
    {
        cv::medianBlur(grayCrop, processed, 3);
    }
    else
    {
        cv::Ptr<cv::CLAHE> clahe{ cv::createCLAHE(m_claheClipLimit,
                                                  cv::Size(m_claheGridSize, m_claheGridSize)) };
        clahe->apply(grayCrop, processed);
    }

    cv::Mat bgrMat{};
    cv::cvtColor(processed, bgrMat, cv::COLOR_GRAY2BGR);

    if(m_debugDir.has_value())
    {
        saveStampDebugImage(*m_debugDir, imagePath, fullGray,
                            cv::Rect(cropX, cropY, safeW, safeH), cornerOpt);
    }

    return { std::move(bgrMat), cornerInCrop };
}




cv::Mat StampImagePreparer::loadGrayImage(const Image& img) const
{
    const int fullW{ img.width() };
    const int fullH{ img.height() };
    const int channels{ img.channels() };
    const unsigned char* rawData{ img.get() };

    if(!rawData || fullW <= 0 || fullH <= 0 || (channels != 1 && channels != 3 && channels != 4))
    {
        return {};
    }

    const int srcType{ (channels == 1) ? CV_8UC1 : (channels == 4 ? CV_8UC4 : CV_8UC3) };
    const int toGrayCode{ (channels == 1) ? -1
                                         : (channels == 4 ? cv::COLOR_RGBA2GRAY
                                                          : cv::COLOR_RGB2GRAY) };

    const cv::Mat srcMat{ fullH, fullW, srcType, const_cast<unsigned char*>(rawData) };
    cv::Mat fullGray{};
    if(toGrayCode == -1)
    {
        fullGray = srcMat.clone();
    }
    else
    {
        cv::cvtColor(srcMat, fullGray, toGrayCode);
    }

    return fullGray;
}




void StampImagePreparer::saveStampDebugImage(const std::filesystem::path& debugDir,
                                             const std::filesystem::path& imagePath,
                                             const cv::Mat& fullGray,
                                             const cv::Rect& cropRect,
                                             const std::optional<cv::Point>& corner) const
{
    if(debugDir.empty())
    {
        return;
    }

    cv::Mat fullDebugVis{};
    cv::cvtColor(fullGray, fullDebugVis, cv::COLOR_GRAY2BGR);
    cv::rectangle(fullDebugVis, cropRect, cv::Scalar(255, 0, 0), 3);
    if(corner.has_value())
    {
        cv::drawMarker(fullDebugVis, *corner, cv::Scalar(0, 200, 0), cv::MARKER_CROSS, 80, 6);
    }

    const auto outPath{ debugDir / pdm::utilities::utf8ToPath(
                           "_" + pdm::utilities::pathToUtf8(imagePath.filename())) };

    if(!matImageWriter(fullDebugVis, outPath))
    {
        shared::diagnostic::Logger::instance().error("saveStampDebugImage: cant write debug_stamp image\n");
    }

    // cv::imwrite(outPath.string(), fullDebugVis);
}


} // end namespace pdm::infrastructure::stamp

