#ifndef STAMP_CORNER_DETECTOR_H
#define STAMP_CORNER_DETECTOR_H

#include <cassert>
#include <optional>
#include <string>
#include <vector>
#include <utility>

#include <opencv2/imgproc.hpp>
#include <opencv2/core/mat.hpp>

#include "path_utils.h"
#include "logger.h"


namespace pdm::infrastructure::stamp
{

    class StampCornerDetector final
    {
    private:
        struct StampSegment
        {
            int start{ 0 };
            int end{ 0 };
            int pos{ 0 };
        };

        using StampLineSegments = std::pair<std::vector<StampSegment>, std::vector<StampSegment>>;


    private:
        std::optional<std::filesystem::path> m_debugDir{ std::nullopt };

        int m_minHorizSegPx{ 55 };          ///< минимальная длина горизонтального сегмента в пикселях,
        int m_minVertSegPx{ 55 };           ///< минимальная длина вертикального сегмента в пикселях
        int m_searchZoneWidthPx{ 1600 };    ///< Ширина области поиска в правом нижнем углу листа.
        int m_searchZoneHeightPx{ 1000 };   ///< Высота области поиска в правом нижнем углу листа.
        int m_maxBorderScanPx{ 140 };       ///< Макс. глубина поиска чёрной полосы сканера у кромки листа, px (при 300 DPI ~12 мм)
        int m_darkPixelThresh{ 70 };        ///< порог тёмного пикселя
        int m_minTwoLineBandWidthPx{ 5 };   ///< ≈0.42 мм при 300 DPI; Минимальная ширина по X полосы с hCount == 2
        int m_minVerticalGridConfirmPx{ 5 };///< ≈0.42 мм при 300 DPI; число подряд идущих строк с vCount ≥ 4, подтверждающих вход в сетку граф

        std::vector<StampSegment> extractStampSegments(const cv::Mat& mask,
                                                       bool horizontal,
                                                       int minLen) const;

        StampLineSegments extractStampLineSegments(const cv::Mat& zone,
                                                   int searchRight,
                                                   int searchBottom) const;

        std::optional<int> findStampEdgeByProfile(const std::vector<StampSegment>& segs,
                                                  int maxCoord,
                                                  int minCoord,
                                                  int minJump,
                                                  size_t minGroupSize,
                                                  int stabilityWidth = 12,
                                                  int clusterTol = 25) const;

        void findStampCornerFallback(const std::vector<StampSegment>& hSegs,
                                     const std::vector<StampSegment>& vSegs,
                                     int searchBottom,
                                     std::optional<int>& foundX,
                                     std::optional<int>& foundY) const;

    public:
        explicit StampCornerDetector(const std::filesystem::path& debugDir = "",
                                     int minHorizSegPx = 55,
                                     int minVertSegPx = 55,
                                     int searchZoneWidthPx = 1600,
                                     int searchZoneHeightPx = 1000,
                                     int maxBorderScanPx = 140,
                                     int darkPixelThresh = 70,
                                     int minTwoLineBandWidthPx = 5,
                                     int minVerticalGridConfirmPx = 5)
            : m_debugDir{ debugDir }
            , m_minHorizSegPx{ minHorizSegPx }
            , m_minVertSegPx{ minVertSegPx }
            , m_searchZoneWidthPx{ searchZoneWidthPx }
            , m_searchZoneHeightPx{ searchZoneHeightPx }
            , m_maxBorderScanPx{ maxBorderScanPx }
            , m_darkPixelThresh{ darkPixelThresh }
            , m_minTwoLineBandWidthPx{ minTwoLineBandWidthPx }
            , m_minVerticalGridConfirmPx{ minVerticalGridConfirmPx }
        {}

        StampCornerDetector(const StampCornerDetector&) = delete;
        StampCornerDetector(StampCornerDetector&&) = delete;
        StampCornerDetector operator=(const StampCornerDetector&) = delete;
        StampCornerDetector operator=(StampCornerDetector&&) = delete;

        /**
         * @brief Находит координаты правого нижнего угла рамки основной надписи на полном скане.
         *
         * @details Вырезает правую нижнюю область чертежа, выделяет длинные горизонтальные и
         * вертикальные линии морфологическим открытием и находит пересечение самой нижней
         * и самой правой линий рамки по гистограммам проекций.
         *
         * @param fullGray Полное изображение чертежа в градациях серого (`CV_8UC1`).
         * @return Координаты `(x, y)` правого нижнего угла штампа на полном изображении
         *         или `std::nullopt`, если линии рамки не обнаружены.
         */
        std::optional<cv::Point> findRightCornerOfStamp(const cv::Mat& fullGray,
                                                        const std::filesystem::path& debugFilename = {}) const;

        void setMinHorizSegPx(int value) noexcept { assert(value >= 0 && "StampCornerDetector::setMinHorizSegPx"); m_minHorizSegPx = value; }
        void setMinVertSegPx(int value) noexcept { assert(value >= 0 && "StampCornerDetector::setMinVertSegPx"); m_minVertSegPx = value; }
        void setSearchZoneWidthPx(int value) noexcept{ assert(value >= 0 && "StampCornerDetector::setSearchZoneWidthPx"); m_searchZoneWidthPx = value; }
        void setSearchZoneHeightPx(int value) noexcept{ assert(value >= 0 && "StampCornerDetector::setSearchZoneHeightPx"); m_searchZoneHeightPx = value; }
        void setMaxBorderScanPx(int value) noexcept{ assert(value >= 0 && "StampCornerDetector::setMaxBorderScanPx"); m_maxBorderScanPx = value; }
        void setDarkPixelThresh(int value) noexcept{ assert(value >= 0 && "StampCornerDetector::setDarkPixelThresh"); m_darkPixelThresh = value; }
        void setDebugDir(const std::filesystem::path& path){ m_debugDir = (path.empty() ? std::optional<std::filesystem::path>{std::nullopt} : path); }
    };

} // end pdm::infrastructure::stamp



#endif // STAMP_CORNER_DETECTOR_H
