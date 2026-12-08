#ifndef STAMP_IMAGE_PREPARER_H
#define STAMP_IMAGE_PREPARER_H

#include <filesystem>

#include <opencv2/core/mat.hpp>
#include <opencv2/imgproc.hpp>

#include "image.h"
#include "diagnostic/logger.h"
#include "path_utils.h"

namespace pdm::infrastructure::stamp
{




cv::Mat loadGrayImage(const Image& img)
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

/**
 * Подготовка исходного скана к дальнейшему анализу.
 * Порядок этапов: загрузка серого изображения -> поиск угла штампа ->
 * чтение DPI -> расчёт и вырезание ROI -> перенос координат угла в ROI ->
 * нормализация размера -> улучшение контраста/сглаживание -> перевод в BGR.
 * Возвращаемый bottomRightCorner уже задан относительно bgrMat, а не полного скана.
 */
std::pair<cv::Mat, cv::Point2f>  prepareStampImage(const std::filesystem::path& imagePath)
{
    Image image{ imagePath };
    constexpr double kReferenceDpi{ 300.0 };

    const cv::Mat fullGray{ loadGrayImage(imagePath) };
    if(fullGray.empty())
    {
        return {};
    }

    double scaleX{ 1.0 };
    double scaleY{ 1.0 };

    if(image.dpiX().has_value() && image.dpiY().has_value())
    {
        scaleX = *image.dpiX() / kReferenceDpi;
        scaleY = *image.dpiY() / kReferenceDpi;
    }

    const auto cornerOpt{ findStampBottomRightCorner(fullGray, imagePath.filename().string()) };

    constexpr double kCropExpansion{ 1.3 };
    const int cropW{ std::max(1, cvRound(kCropW * scaleX * kCropExpansion)) };
    const int cropH{ std::max(1, cvRound(kCropH * scaleY * kCropExpansion)) };
    const int offsetX{ std::max(0, cvRound(kOffsetX * scaleX)) };
    const int offsetY{ std::max(0, cvRound(kOffsetY * scaleY)) };
    const int padRight{ cvRound(kCornerPadRightPx * scaleX) };
    const int padBottom{ cvRound(kCornerPadBottomPx * scaleY) };

    const int scanW{ fullGray.cols };
    const int scanH{ fullGray.rows };
    int cropX{ std::max(0, scanW - offsetX - cropW) };
    int cropY{ std::max(0, scanH - offsetY - cropH) };

    cv::Point rawCorner{ scanW - offsetX - padRight, scanH - offsetY - padBottom };
    if(cornerOpt.has_value())
    {
        rawCorner = *cornerOpt;
        cropX = std::clamp(cornerOpt->x + padRight - cropW, 0, std::max(0, scanW - cropW));
        cropY = std::clamp(cornerOpt->y + padBottom - cropH, 0, std::max(0, scanH - cropH));
    }
    else
    {
        m_logger.warning(std::format("[OpenCV-DNN] Stamp frame corner not found, using fallback crop for: {}\n", imagePath.filename().string()));
    }

    const int safeW{ std::min(cropW, scanW - cropX) };
    const int safeH{ std::min(cropH, scanH - cropY) };
    cv::Mat grayCrop{ fullGray(cv::Rect(cropX, cropY, safeW, safeH)).clone() };

    // Переводим координаты правого нижнего угла рамки из полного скана в нормализованный кроп (kCropW x kCropH)
    const float normScaleX{ static_cast<float>(kCropW) / static_cast<float>(std::max(1, safeW)) };
    const float normScaleY{ static_cast<float>(kCropH) / static_cast<float>(std::max(1, safeH)) };
    const cv::Point2f cornerInCrop{
        std::clamp((rawCorner.x - cropX) * normScaleX, 0.0f, static_cast<float>(kCropW - 1)),
        std::clamp((rawCorner.y - cropY) * normScaleY, 0.0f, static_cast<float>(kCropH - 1))
    };

    if(grayCrop.cols != kCropW || grayCrop.rows != kCropH)
    {
        cv::resize(grayCrop, grayCrop, cv::Size(kCropW, kCropH), 0.0, 0.0,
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
        cv::Ptr<cv::CLAHE> clahe{ cv::createCLAHE(kClaheClipLimit, cv::Size(kClaheGridSize, kClaheGridSize)) };
        clahe->apply(grayCrop, processed);
    }

    cv::Mat bgrMat{};
    cv::cvtColor(processed, bgrMat, cv::COLOR_GRAY2BGR);

    if(!m_debugStampDir.empty())
    {
        saveStampDebugImage(m_debugStampDir, imagePath, fullGray,
                            cv::Rect(cropX, cropY, safeW, safeH), cornerOpt);
    }

    return { std::move(bgrMat), cornerInCrop };
}

} // end namespace pdm::infrastructure::stamp
#endif // STAMP_IMAGE_PREPARER_H
