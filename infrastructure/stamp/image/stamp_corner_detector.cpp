#include "stamp_corner_detector.h"

#include <cmath>
#include <format>
#include <opencv2/imgcodecs.hpp>

namespace pdm::infrastructure::stamp
{

std::optional<cv::Point> StampCornerDetector::findRightCornerOfStamp(const cv::Mat& fullGray,
                                                                     std::string_view debugFilename) const
{
    if(fullGray.empty() || fullGray.type() != CV_8UC1)
    {
        return std::nullopt;
    }

    // Зона поиска — это НЕ копия: cv::Mat от Rect создаёт лишь заголовок,
    // разделяющий данные с fullGray. Стоимость — O(1). Зона нужна не ради
    // скорости кропа, а чтобы:
    //   1) исключить рамку листа и содержимое чертежа из поиска угла штампа;
    //   2) привязать пороги (searchRight/searchBottom, zoneW/4, zoneH/2)
    //      к фиксированной системе координат;
    //   3) ограничить стоимость downstream-морфологии (O(W×H) на каждую
    //      операцию) независимо от формата и DPI скана.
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
            int bestDist{ 16 };     // «максимально допустимое расстояние + 1»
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
                if((*twoLinesStartX - x) >= m_minTwoLineBandWidthPx)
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
                if(++streakY >= m_minVerticalGridConfirmPx)
                {
                    const int rawBottomY{ y + m_minVerticalGridConfirmPx - 1 };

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
    if(!m_debugDir.has_value() && !debugFilename.empty())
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

        const auto outPath{ *m_debugDir / pdm::utilities::utf8ToPath(std::format("debug_lines_{}", debugFilename)) };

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
    // connectedComponentsWithStats возвращает четыре результата:
    //  - labels:    CV_32S, карта меток (0 = фон, 1..n-1 = компоненты);
    //  - stats:     CV_32S, матрица N×5 со статистикой по каждому компоненту
    //               (LEFT, TOP, WIDTH, HEIGHT, AREA — см. enum cv::CC_STAT_*);
    //  - centroids: CV_64F, матрица N×2 с координатами центроидов (здесь не нужна);
    //  - n:         общее число компонент, ВКЛЮЧАЯ фон под индексом 0.
    // labels и centroids нам не нужны — передаём пустые cv::Mat, чтобы
    // не тратить память и время на их заполнение.
    cv::Mat labels{}, stats{}, centroids{};
    const int componentCount{ cv::connectedComponentsWithStats(mask, labels, stats, centroids) };

    std::vector<StampSegment> segments{};
    segments.reserve(static_cast<size_t>(componentCount));

    // Индекс 0 — фон: его bounding box совпадает со всем кадром и смысла
    // как «отрезок» не несёт. Реальные компоненты начинаются с 1.
    for(int i{ 1 }; i < componentCount; ++i)
    {
        // stats — двумерная матрица: строка = компонент, колонка = поле CC_STAT_*.
        // at<int>(row, col) — типизированный доступ; тип обязан совпадать с CV_32S.
        const int left   { stats.at<int>(i, cv::CC_STAT_LEFT)   };
        const int top    { stats.at<int>(i, cv::CC_STAT_TOP)    };
        const int width  { stats.at<int>(i, cv::CC_STAT_WIDTH)  };
        const int height { stats.at<int>(i, cv::CC_STAT_HEIGHT) };
        if(horizontal && width >= minLen)
        {
            segments.push_back({ left, left + width - 1, top + height / 2 });
        }
        else if(!horizontal && height >= minLen)
        {
            segments.push_back({ top, top + height - 1, left + width / 2 });
        }
    }
    return segments;
}

std::optional<int> StampCornerDetector::findStampEdgeByProfile(const std::vector<StampSegment>& segs,
                                                               int maxCoord,
                                                               int minCoord,
                                                               int minJump,
                                                               size_t minGroupSize,
                                                               int stabilityWidth,
                                                               int clusterTol) const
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




void StampCornerDetector::findStampCornerFallback(const std::vector<StampSegment>& hSegs,
                                                  const std::vector<StampSegment>& vSegs,
                                                  int searchBottom,
                                                  std::optional<int>& foundX,
                                                  std::optional<int>& foundY) const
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




bool StampCornerDetector::writeMatAsImage(const cv::Mat& img, const std::filesystem::path& path) const
{
    std::vector<uchar> buf;
    const std::string ext{ pdm::utilities::pathToUtf8(path.extension()) };
    if(!cv::imencode(ext, img, buf))
    {
        return false;
    }

    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if(!ofs)
    {
        return false;
    }

    ofs.write(reinterpret_cast<const char*>(buf.data()),
              static_cast<std::streamsize>(buf.size()));
    return static_cast<bool>(ofs);
}

} // end namespace pdm::infrastructure::stamp
