#include "stamp_corner_detector.h"

#include <cmath>

namespace pdm::infrastructure::stamp
{

std::optional<cv::Point> StampCornerDetector::findRightCornerOfStamp(const cv::Mat& fullGray,
                                                                     std::string_view debugFilename) const
{
    if(fullGray.empty() || fullGray.type() != CV_8UC1)
    {
        return std::nullopt;
    }

    // TODO может быть вырезание штампа и не нужно сейчас, алгоритм же поменялся,
    // но возможно сейчас все равно быстрее, т.к. отрезки ищутся не по всему чертежу...
    // 1. Вырезаем правую нижнюю область поиска
    const int zoneW{ std::min(m_searchZoneWidthPx, fullGray.cols) };
    const int zoneH{ std::min(m_searchZoneHeightPx, fullGray.rows) };
    if(zoneW <= 200 || zoneH <= 200)
    {
        return std::nullopt;
    }

    const int offsetX{ fullGray.cols - zoneW };
    const int offsetY{ fullGray.rows - zoneH };
    const cv::Mat zone{ fullGray(cv::Rect(offsetX, offsetY, zoneW, zoneH)) };

    // 2. Адаптивно отсекаем чёрные поля сканера только у самой кромки листа:
    //    как только встретили 6 подряд светлых столбцов/строк — останавливаемся
    int searchRight{ zoneW - 1 };
    int cleanStreakX{ 0 };
    for(int x{ zoneW - 1 }; x > std::max(zoneW / 2, zoneW - m_maxBorderScanPx); --x)
    {
        const int darkPixels{ zoneH - cv::countNonZero(zone.col(x) > m_darkPixelThresh) };
        if(darkPixels > static_cast<int>(zoneH * 0.45))
        {
            searchRight = x - 6;
            cleanStreakX = 0;
        }
        else if(++cleanStreakX >= 6 && searchRight < zoneW - 1)
        {
            break;
        }
    }

    int searchBottom{ zoneH - 1 };
    int cleanStreakY{ 0 };
    for(int y{ zoneH - 1 }; y > std::max(zoneH / 2, zoneH - m_maxBorderScanPx); --y)
    {
        const int darkPixels{ zoneW - cv::countNonZero(zone.row(y) > m_darkPixelThresh) };
        if(darkPixels > static_cast<int>(zoneW * 0.45))
        {
            searchBottom = y - 6;
            cleanStreakY = 0;
        }
        else if(++cleanStreakY >= 6 && searchBottom < zoneH - 1)
        {
            break;
        }
    }

    const auto& [hSegs, vSegs]{ extractStampLineSegments(zone, searchRight, searchBottom) };

    // Подсчёт уникальных по координате pos линий (с допуском ±8 px, чтобы разрыв/нахлёст не
    // считался дважды)
    auto countUniqueLinesAt{
        [](const std::vector<StampSegment>& segs,
           int coord,
           int minLength,
           int minPos,
           int maxPos) -> int
        {
            std::vector<int> positions{};
            for(const auto& s : segs)
            {
                if((s.end - s.start) < minLength || s.pos < minPos || s.pos > maxPos)
                {
                    continue;
                }
                if(s.start <= coord && coord <= s.end)
                {
                    const bool duplicate{ std::any_of(positions.begin(), positions.end(), [&](int p) {
                        return std::abs(p - s.pos) <= 8;
                    }) };
                    if(!duplicate)
                    {
                        positions.push_back(s.pos);
                    }
                }
            }
            return static_cast<int>(positions.size());
        } };

    // Привязка найденного X к точной координате ближайшей вертикальной линии рамки (±15 px)
    auto snapToVerticalLine{
        [&vSegs](int rawX) -> int
        {
            int snappedX{ rawX };
            int bestDist{ 16 };
            for(const auto& v : vSegs)
            {
                const int dist{ std::abs(v.pos - rawX) };
                if(dist < bestDist)
                {
                    bestDist = dist;
                    snappedX = v.pos;
                }
            }
            return snappedX;
        } };

    // 3. Двигаемся СПРАВА НАЛЕВО по горизонтальным линиям:
    //    - 3 линии -> 100% внутри штампа (отскакиваем к началу зоны из >= 2 линий);
    //    - 2 линии -> запоминаем начало (twoLinesStartX);
    //    - уменьшение (< 2 линий) -> прошли графу «Лист» Формы 2а без нижней линии,
    //      отскакиваем назад в twoLinesStartX — это правая граница штампа.
    std::optional<int> foundX{ std::nullopt };
    std::optional<int> twoLinesStartX{ std::nullopt };
    constexpr int kMinValidSpanPx{ 5 };
    const int minHorizY{ std::max(0, searchBottom - 650) }; // 650 высота от нижней границы листа

    for(int x{ searchRight }; x >= zoneW / 4; --x)
    {
        const int hCount{ countUniqueLinesAt(hSegs, x, 50, minHorizY, searchBottom) };

        if(hCount >= 3)
        {
            const int rawRightX{ twoLinesStartX.value_or(x) };
            foundX = snapToVerticalLine(rawRightX);
            break;
        }
        else if(hCount == 2)
        {
            if(!twoLinesStartX.has_value())
            {
                twoLinesStartX = x;
            }
        }
        else
        {
            if(twoLinesStartX.has_value())
            {
                if((*twoLinesStartX - x) >= kMinValidSpanPx)
                {
                    foundX = snapToVerticalLine(*twoLinesStartX);
                    break;
                }
                twoLinesStartX.reset();
            }
        }
    }

    if(!foundX.has_value() && twoLinesStartX.has_value())
    {
        foundX = snapToVerticalLine(*twoLinesStartX);
    }

    // 4. Двигаемся СНИЗУ ВВЕРХ по вертикальным линиям (в пределах ширины штампа левее foundX):
    //    когда стало >= 4 вертикальных линий — мы вошли в сетку граф штампа снизу.
    std::optional<int> foundY{ std::nullopt };
    constexpr int kConfirmStreakPx{ 5 };

    if(foundX.has_value())
    {
        int streakY{ 0 };
        const int minStampX{ 0 };
        const int maxStampX{ std::min(searchRight, *foundX + 15) };

        for(int y{ searchBottom }; y >= 20; --y)
        {
            const int vCount{ countUniqueLinesAt(vSegs, y, 30, minStampX, maxStampX) };
            if(vCount >= 4)
            {
                if(++streakY >= kConfirmStreakPx)
                {
                    const int rawBottomY{ y + kConfirmStreakPx - 1 };

                    // Привязываем к точной координате нижней горизонтальной линии штампа (±15 px)
                    int snappedY{ rawBottomY };
                    int bestDist{ 18 };
                    for(const auto& h : hSegs)
                    {
                        if((h.end - h.start) >= 50 && std::abs(h.end - *foundX) <= 25)
                        {
                            const int dist{ std::abs(h.pos - rawBottomY) };
                            if(dist < bestDist)
                            {
                                bestDist = dist;
                                snappedY = h.pos;
                            }
                        }
                    }
                    foundY = snappedY;
                    break;
                }
            }
            else
            {
                streakY = 0;
            }
        }
    }

    // 5. Резервные этапы поиска: сначала профильный поиск findStampEdgeByProfile, затем кластерный fallback
    if(!foundX.has_value())
    {
        foundX = findStampEdgeByProfile(hSegs, searchRight, zoneW / 4, 2, 2);
    }

    if(!foundY.has_value())
    {
        foundY = findStampEdgeByProfile(vSegs, searchBottom, 20, 4, 2);
    }
    findStampCornerFallback(hSegs, vSegs, searchBottom, foundX, foundY);


    // 6. Сохранение отладочного изображения с линиями и итоговым крестом
    if(!m_debugLinesDir.empty() && !debugFilename.empty())
    {
        cv::Mat linesVis{};
        cv::cvtColor(zone, linesVis, cv::COLOR_GRAY2BGR);

        // Жёлтые линии: границы отсечения чёрных полос сканера (searchRight, searchBottom)
        cv::line(linesVis, cv::Point(searchRight, 0), cv::Point(searchRight, zoneH - 1), cv::Scalar(0, 255, 255), 1);
        cv::line(linesVis, cv::Point(0, searchBottom), cv::Point(zoneW - 1, searchBottom), cv::Scalar(0, 255, 255), 1);

        // Красные линии: все найденные горизонтальные сегменты (hSegs)
        for(const auto& h : hSegs)
        {
            cv::line(linesVis, cv::Point(h.start, h.pos), cv::Point(h.end, h.pos), cv::Scalar(0, 0, 255), 2);
        }

        // Голубые линии: все найденные вертикальные сегменты (vSegs)
        for(const auto& v : vSegs)
        {
            cv::line(linesVis, cv::Point(v.pos, v.start), cv::Point(v.pos, v.end), cv::Scalar(255, 255, 0), 2);
        }

        // Зелёный крест: итоговое решение (foundX, foundY)
        if(foundX.has_value() && foundY.has_value())
        {
            cv::drawMarker(linesVis, cv::Point(*foundX, *foundY), cv::Scalar(0, 255, 0), cv::MARKER_CROSS, 40, 3);
        }

        const auto outPath{ m_debugLinesDir / pdm::utilities::utf8ToPath("debug_lines_" + debugFilename) };

        if (!writeMatAsImage(linesVis, outPath))
        {
            shared::diagnostic::Logger::instance().error(
                "findStampBottomRightCorner: cant write debug_lines image\n");
        }
    }


    if(!foundX.has_value() || !foundY.has_value())
    {
        return std::nullopt;
    }

    return cv::Point(offsetX + *foundX, offsetY + *foundY);
}




StampCornerDetector::StampLineSegments
    StampCornerDetector::extractStampLineSegments(const cv::Mat& zone,
                                              int searchRight,
                                              int searchBottom) const
{
    cv::Mat denoised{};
    cv::medianBlur(zone, denoised, 3);

    cv::Mat binary{};
    cv::adaptiveThreshold(denoised, binary, 255,
                          cv::ADAPTIVE_THRESH_GAUSSIAN_C,
                          cv::THRESH_BINARY_INV, 25, 15);

    if(searchRight < zone.cols - 1)
    {
        binary.colRange(std::max(0, searchRight + 1), zone.cols).setTo(0);
    }
    if(searchBottom < zone.rows - 1)
    {
        binary.rowRange(std::max(0, searchBottom + 1), zone.rows).setTo(0);
    }

    // Шаг 1: Уничтожаем мелкие штрихи и зернистую сыпь принтера (куски короче 22 px по горизонтали и 14 px по вертикали)
    // ДО того, как склеивать разрывы — иначе точки шума сцепятся в ложные линии
    cv::Mat cleanH{}, cleanV{};
    cv::morphologyEx(binary, cleanH, cv::MORPH_OPEN,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(22, 1)));
    cv::morphologyEx(binary, cleanV, cv::MORPH_OPEN,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, 14)));

    // Шаг 2: Склеиваем белые проплешины (до 26 px) только в уже выживших реальных линиях
    cv::Mat closedH{}, closedV{};
    cv::morphologyEx(cleanH, closedH, cv::MORPH_CLOSE,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(26, 1)));
    cv::morphologyEx(cleanV, closedV, cv::MORPH_CLOSE,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, 12)));

    // Шаг 3: Отбираем линии рамки
    // при этом шум принтера уже отсеян на Шаге 1 ядром 22 px)
    cv::Mat horizMask{}, vertMask{};
    cv::morphologyEx(closedH, horizMask, cv::MORPH_OPEN,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(m_minHorizSegPx, 1)));
    cv::morphologyEx(closedV, vertMask, cv::MORPH_OPEN,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, m_minVertSegPx)));

    const auto hSegs{ extractStampSegments(horizMask, true, m_minHorizSegPx) };
    const auto vSegs{ extractStampSegments(vertMask, false, m_minVertSegPx) };

    return { hSegs, vSegs };
}




std::vector<StampCornerDetector::StampSegment>
    StampCornerDetector::extractStampSegments(const cv::Mat& mask,
                                              bool horizontal,
                                              int minLen) const
{
    cv::Mat labels{}, stats{}, centroids{};
    const int n{ cv::connectedComponentsWithStats(mask, labels, stats, centroids) };
    std::vector<StampSegment> segs{};
    segs.reserve(static_cast<size_t>(n));
    for(int i{ 1 }; i < n; ++i)
    {
        const int l{ stats.at<int>(i, cv::CC_STAT_LEFT) };
        const int t{ stats.at<int>(i, cv::CC_STAT_TOP) };
        const int w{ stats.at<int>(i, cv::CC_STAT_WIDTH) };
        const int h{ stats.at<int>(i, cv::CC_STAT_HEIGHT) };
        if(horizontal && w >= minLen)
        {
            segs.push_back({ l, l + w - 1, t + h / 2 });
        }
        else if(!horizontal && h >= minLen)
        {
            segs.push_back({ t, t + h - 1, l + w / 2 });
        }
    }
    return segs;
}
} // end namespace pdm::infrastructure::stamp
