#ifndef STAMP_CORNER_DETECTOR_H
#define STAMP_CORNER_DETECTOR_H

#include <cassert>
#include <optional>
#include <string>

#include <opencv2/imgproc.hpp>
#include <opencv2/core/mat.hpp>

#include "path_utils.h"
#include "logger.h"










std::optional<int> findStampEdgeByProfile(const std::vector<StampSegment>& segs,
                                          int maxCoord,
                                          int minCoord,
                                          int minJump,
                                          size_t minGroupSize,
                                          int stabilityWidth = 12,
                                          int clusterTol = 25)
{
    if(maxCoord - minCoord <= stabilityWidth || segs.empty())
    {
        return std::nullopt;
    }

    std::vector<int> profile(static_cast<size_t>(maxCoord + 1), 0);
    for(const auto& segment : segs)
    {
        const int a{ std::clamp(segment.start, 0, maxCoord) };
        const int b{ std::clamp(segment.end, 0, maxCoord) };
        for(int coord{ a }; coord <= b; ++coord)
        {
            ++profile[static_cast<size_t>(coord)];
        }
    }

    std::vector<int> edgeSamples{};
    for(int coord{ maxCoord }; coord > std::max(minCoord, maxCoord - 15); --coord)
    {
        edgeSamples.push_back(profile[static_cast<size_t>(coord)]);
    }
    std::sort(edgeSamples.begin(), edgeSamples.end());
    const int baseline{ edgeSamples.empty() ? 0 : edgeSamples[edgeSamples.size() / 2] };

    int stableEntry{ -1 };
    int streak{ 0 };
    for(int coord{ maxCoord }; coord >= minCoord; --coord)
    {
        if(profile[static_cast<size_t>(coord)] - baseline >= minJump)
        {
            ++streak;
            if(streak >= stabilityWidth)
            {
                stableEntry = coord;
                break;
            }
        }
        else
        {
            streak = 0;
        }
    }

    if(stableEntry < 0)
    {
        return std::nullopt;
    }

    std::vector<int> ends{};
    for(const auto& segment : segs)
    {
        if(segment.start <= stableEntry && segment.end >= stableEntry)
        {
            ends.push_back(segment.end);
        }
    }
    if(ends.size() < minGroupSize)
    {
        return std::nullopt;
    }

    std::sort(ends.begin(), ends.end(), std::greater<int>());
    std::vector<int> bestCluster{};
    for(size_t i{ 0 }; i < ends.size(); ++i)
    {
        std::vector<int> cluster{};
        for(size_t j{ i }; j < ends.size(); ++j)
        {
            if(ends[i] - ends[j] <= clusterTol)
            {
                cluster.push_back(ends[j]);
            }
        }
        if(cluster.size() >= minGroupSize)
        {
            bestCluster = std::move(cluster);
            break;
        }
    }

    if(bestCluster.size() < minGroupSize)
    {
        return std::nullopt;
    }

    std::sort(bestCluster.begin(), bestCluster.end());
    return bestCluster[bestCluster.size() / 2];
}

void findStampCornerFallback(const std::vector<StampSegment>& hSegs,
                             const std::vector<StampSegment>& vSegs,
                             int searchBottom,
                             std::optional<int>& foundX,
                             std::optional<int>& foundY)
{
    // Запасной поиск напрямую по длинным отрезкам штампа, если профильный поиск не сработал
    if(!foundY.has_value() || !foundX.has_value())
    {
        // 1. Собираем все горизонтальные отрезки длиннее 100 px
        std::vector<StampSegment> longH{};
        for(const auto& s : hSegs)
        {
            if((s.end - s.start) >= 100 && s.pos <= searchBottom - 5)
            {
                longH.push_back(s);
            }
        }

        // 2. Ищем самый правый кластер из >= 2 горизонтальных линий, заканчивающихся на одной вертикали (±25 px)
        if(!foundX.has_value() && !longH.empty())
        {
            std::sort(longH.begin(), longH.end(), [](const StampSegment& a, const StampSegment& b) {
                return a.end > b.end;
            });

            for(size_t i{ 0 }; i < longH.size(); ++i)
            {
                std::vector<int> clusterX{};
                for(size_t j{ i }; j < longH.size(); ++j)
                {
                    if(longH[i].end - longH[j].end <= 25)
                    {
                        clusterX.push_back(longH[j].end);
                    }
                }
                if(clusterX.size() >= 2)
                {
                    std::sort(clusterX.begin(), clusterX.end());
                    foundX = clusterX[clusterX.size() / 2];
                    break;
                }
            }
        }

        // 3. Зная foundX, ищем нижнюю границу foundY по вертикальным линиям вблизи foundX (±30 px)
        //    или по самой нижней горизонтальной линии из этого кластера
        if(foundX.has_value() && !foundY.has_value())
        {
            int maxVertEndY{ -1 };
            for(const auto& v : vSegs)
            {
                if(std::abs(v.pos - *foundX) <= 30 && v.end <= searchBottom - 5)
                {
                    maxVertEndY = std::max(maxVertEndY, v.end);
                }
            }

            int maxHorizPosY{ -1 };
            for(const auto& h : longH)
            {
                if(std::abs(h.end - *foundX) <= 25)
                {
                    maxHorizPosY = std::max(maxHorizPosY, h.pos);
                }
            }

            if(maxVertEndY > 0 || maxHorizPosY > 0)
            {
                foundY = std::max(maxVertEndY, maxHorizPosY);
            }
        }
    }

}



namespace pdm::infrastructure::stamp
{

    class StampCornerDetector final
    {
    private:
        struct StampLineSegments;
        struct StampSegment;

    private:
        std::optional<std::filesystem::path> m_debugDir{ std::nullopt };

        int m_minHorizSegPx{ 55 };          ///< минимальная длина горизонтального сегмента в пикселях,
        int m_minVertSegPx{ 55 };           ///< минимальная длина вертикального сегмента в пикселях
        int m_searchZoneWidthPx{ 1600 };    ///< Ширина области поиска в правом нижнем углу листа.
        int m_searchZoneHeightPx{ 1000 };   ///< Высота области поиска в правом нижнем углу листа.
        int m_maxBorderScanPx{ 140 };       ///< Макс. глубина поиска чёрной полосы сканера у кромки листа, px (при 300 DPI ~12 мм)
        int m_darkPixelThresh{ 70 };        ///< порог тёмного пикселя

        std::vector<StampSegment> extractStampSegments(const cv::Mat& mask,
                                                       bool horizontal,
                                                       int minLen) const;

        StampLineSegments extractStampLineSegments(const cv::Mat& zone,
                                                   int searchRight,
                                                   int searchBottom) const;

    public:
        StampCornerDetector() = default;

        explicit StampCornerDetector(const std::filesystem::path& debugDir = "",
                                     int minHorizSegPx = 55,
                                     int minVertSegPx = 55,
                                     int searchZoneWidthPx = 1600,
                                     int searchZoneHeightPx = 1000,
                                     int maxBorderScanPx = 140,
                                     int darkPixelThresh = 70)
            : m_debugDir{ debugDir }
            , m_minHorizSegPx{ minHorizSegPx }
            , m_minVertSegPx{ minVertSegPx }
            , m_searchZoneWidthPx{ searchZoneWidthPx }
            , m_searchZoneHeightPx{ searchZoneHeightPx }
            , m_maxBorderScanPx{ maxBorderScanPx }
            , m_darkPixelThresh{ darkPixelThresh }
        {}

        StampCornerDetector(const StampCornerDetector&) = delete;
        StampCornerDetector(StampCornerDetector&&) = delete;
        StampCornerDetector operator=(const StampCornerDetector&) = delete;
        StampCornerDetector operator=(StampCornerDetector&&) = delete;

        std::optional<cv::Point> findRightCornerOfStamp(const cv::Mat& fullGray,
                                                        std::string_view debugFilename = {}) const;

        void setMinHorizSegPx(int value) noexcept { assert(value >= 0 && "StampCornerDetector::setMinHorizSegPx"); m_minHorizSegPx = value; }
        void setMinVertSegPx(int value) noexcept { assert(value >= 0 && "StampCornerDetector::setMinVertSegPx"); m_minVertSegPx = value; }
        void setSearchZoneWidthPx(int value) noexcept{ assert(value >= 0 && "StampCornerDetector::setSearchZoneWidthPx"); m_searchZoneWidthPx = value; }
        void setSearchZoneHeightPx(int value) noexcept{ assert(value >= 0 && "StampCornerDetector::setSearchZoneHeightPx"); m_searchZoneHeightPx = value; }
        void setMaxBorderScanPx(int value) noexcept{ assert(value >= 0 && "StampCornerDetector::setMaxBorderScanPx"); m_maxBorderScanPx = value; }
        void setDarkPixelThresh(int value) noexcept{ assert(value >= 0 && "StampCornerDetector::setDarkPixelThresh"); m_darkPixelThresh = value; }
        void setDebugDir(const std::filesystem::path& path){ m_debugDir = (path.empty() ? std::optional<std::filesystem::path>{std::nullopt} : path); }

    private:
        struct StampSegment
        {
            int start{ 0 };
            int end{ 0 };
            int pos{ 0 };
        };

        struct StampLineSegments
        {
            std::vector<StampSegment> horizontal{};
            std::vector<StampSegment> vertical{};
        };
    };

} // end pdm::infrastructure::stamp



#endif // STAMP_CORNER_DETECTOR_H
