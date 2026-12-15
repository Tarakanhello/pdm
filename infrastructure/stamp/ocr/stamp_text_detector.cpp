#include "stamp_text_detector.h"


#include <clipper.hpp>
#include <opencv2/imgproc.hpp>


#include "diagnostic/logger.h"

namespace pdm::infrastructure::stamp
{

/**
 * Первый нейросетевой проход: DBNet ищет, ГДЕ находится текст.
 * Изображение приводится к размеру входа детектора и нормализуется,
 * затем m_detNet.forward() выдаёт карту вероятностей. findTextBoxes()
 * превращает эту карту в геометрические TextBox. Сами строки здесь не читаются.
 */
std::vector<TextBox> TextDetector::detectTextBoxes(const cv::Mat& bgrMat) const
{
    if(!isReady())
    {
        return {};
    }

    // 1. Приводим штамп к фиксированному размеру 1024x1024 и переводим пиксели из [0..255] в [0.0..1.0]
    cv::Mat rgbMat{};
    cv::cvtColor(bgrMat, rgbMat, cv::COLOR_BGR2RGB);

    cv::Mat detInput{};
    cv::resize(rgbMat, detInput, cv::Size(m_detInputWidth, m_detInputHeight));
    detInput.convertTo(detInput, CV_32FC3, m_pixelScale);

    // 2. Применяем стандартизацию ImageNet: (pixel - mean) / std, как при обучении PP-OCRv4
    cv::subtract(detInput, m_imageNetMean, detInput);
    cv::divide(detInput, m_imageNetStd, detInput);

    // 3. Преобразуем матрицу из формата HWC в 4D-тензор NCHW (1x3x1024x1024) и меняем BGR -> RGB (swapRB = true)
    cv::Mat detBlob{ cv::dnn::blobFromImage(detInput, 1.0, cv::Size(), cv::Scalar(), false, false) };
    m_detNet->setInput(detBlob);

    // 4. Выполняем прямой проход нейросети, получая карту вероятностей текста размером 1024x1024
    cv::Mat detOut{ m_detNet->forward() };
    if(detOut.empty() || detOut.total() < static_cast<size_t>(m_detInputHeight) * m_detInputWidth)
    {
        shared::diagnostic::Logger::instance().error("[OpenCV-DNN] ERROR: Invalid detOut shape!\n");
        return {};
    }

    // 5. Оборачиваем выходной буфер в 2D-матрицу без копирования памяти и извлекаем контуры текстовых строк
    const cv::Mat probMap{ m_detInputHeight, m_detInputWidth, CV_32FC1, detOut.data };
    const float scaleX{ static_cast<float>(bgrMat.cols) / static_cast<float>(m_detInputWidth) };
    const float scaleY{ static_cast<float>(bgrMat.rows) / static_cast<float>(m_detInputHeight) };

    return findTextBoxes(probMap, scaleX, scaleY);
}



std::vector<TextBox> TextDetector::findTextBoxes(const cv::Mat& probMap, float scaleX, float scaleY) const
{
    // 1. Бинаризуем карту вероятностей: пиксели выше boxThresh (0.3) становятся белыми (текст)
    cv::Mat bitMap{};
    cv::threshold(probMap, bitMap, m_dbBoxThresh, 255.0, cv::THRESH_BINARY);
    bitMap.convertTo(bitMap, CV_8UC1);

    // 2. Находим замкнутые контуры текстовых пятен на бинарной маске
    std::vector<std::vector<cv::Point>> contours{};
    cv::findContours(bitMap, contours, cv::RETR_LIST, cv::CHAIN_APPROX_SIMPLE);

    // 3. Преобразуем каждый валидный контур в текстовый блок
    std::vector<TextBox> boxes{};
    for(const auto& contour : contours)
    {
        if(auto box{ contourToTextBox(contour, probMap, scaleX, scaleY) })
        {
            boxes.push_back(std::move(*box));
        }
    }

    // 4. Сортируем боксы в порядке чтения: сверху вниз, а на одной строке — слева направо
    std::sort(boxes.begin(), boxes.end(), [this](const TextBox& a, const TextBox& b) {
        if(std::abs(a.box.front().y - b.box.front().y) > m_sameLineThresholdPx)
        {
            return a.box.front().y < b.box.front().y;
        }
        return a.box.front().x < b.box.front().x;
    });

    return boxes;
}




std::optional<TextBox> TextDetector::
    contourToTextBox(const std::vector<cv::Point>& contour,
                     const cv::Mat& probMap,
                     float scaleX, float scaleY) const
{
    if(contour.size() < m_minContourPoints)
    {
        return std::nullopt;
    }

    // 1. Отсеиваем слишком мелкие артефакты (точки, обрывки линий рамки)
    const cv::RotatedRect rect{ cv::minAreaRect(contour) };
    if(std::min(rect.size.width, rect.size.height) < m_minRawBoxSizePx)
    {
        return std::nullopt;
    }

    // 2. Вычисляем среднюю уверенность нейросети строго внутри пикселей текущего контура
    const cv::Rect bounding{ cv::boundingRect(contour) & cv::Rect(0, 0, probMap.cols, probMap.rows) };
    if(bounding.width <= 0 || bounding.height <= 0)
    {
        return std::nullopt;
    }

    cv::Mat mask{ cv::Mat::zeros(bounding.size(), CV_8UC1) };
    std::vector<cv::Point> shiftedContour{};
    shiftedContour.reserve(contour.size());
    for(const auto& pt : contour)
    {
        shiftedContour.emplace_back(pt.x - bounding.x, pt.y - bounding.y);
    }
    cv::fillPoly(mask, std::vector<std::vector<cv::Point>>{ shiftedContour }, cv::Scalar(1));

    const float meanScore{ static_cast<float>(*(cv::mean(probMap(bounding), mask).val)) };
    if(meanScore < m_dbBoxScoreThresh)
    {
        return std::nullopt;
    }

    // 3. Компенсируем сжатие DBNet: расширяем контур наружу через библиотеку Clipper
    std::array<cv::Point2f, m_minContourPoints> vertices{};
    rect.points(vertices.data());
    const std::vector<cv::Point2f> boxPts(vertices.begin(), vertices.end());

    const auto unclipped{ unclipBox(boxPts) };
    if(unclipped.size() < m_minContourPoints)
    {
        return std::nullopt;
    }

    const cv::RotatedRect unclippedRect{ cv::minAreaRect(unclipped) };
    if(std::min(unclippedRect.size.width, unclippedRect.size.height) < m_minUnclippedBoxSizePx)
    {
        return std::nullopt;
    }

    // 4. Масштабируем координаты из сетки 1024x1024 обратно в пиксели исходного штампа
    unclippedRect.points(vertices.data());
    std::vector<cv::Point2f> finalBox{};
    finalBox.reserve(m_minContourPoints);
    for(const auto& v : vertices)
    {
        const float x{ std::clamp(v.x * scaleX, 0.0f, static_cast<float>(probMap.cols) * scaleX - 1.0f) };
        const float y{ std::clamp(v.y * scaleY, 0.0f, static_cast<float>(probMap.rows) * scaleY - 1.0f) };
        finalBox.emplace_back(x, y);
    }

    return TextBox{ orderPointsClockwise(finalBox), meanScore, "" };
}





std::vector<cv::Point2f> TextDetector::unclipBox(const std::vector<cv::Point2f>& box) const
{
    // 1. Вычисляем площадь и периметр сжатого контура DBNet (защищаемся от деления на ноль)
    double area{ std::abs(cv::contourArea(box)) };
    double length{ cv::arcLength(box, true) };
    if(length <= 1e-5)
    {
        return box;
    }

    // 2. Рассчитываем величину равномерного отступа наружу в пикселях по формуле из статьи DBNet
    double distance{ area * m_dbUnclipRatio / length };

    // 3. Переводим вершины в целочисленный формат библиотеки ClipperLib
    ClipperLib::ClipperOffset offset{};
    ClipperLib::Path path{};
    for(const auto& pt : box)
    {
        path << ClipperLib::IntPoint(ClipperLib::cInt(pt.x),
                                     ClipperLib::cInt(pt.y));
    }

    // 4. Выполняем эквидистантное расширение замкнутого полигона наружу на distance пикселей
    offset.AddPath(path, ClipperLib::jtRound, ClipperLib::etClosedPolygon);

    ClipperLib::Paths solution{};
    offset.Execute(solution, distance);

    if(solution.empty())
    {
        return box;
    }

    // 5. Конвертируем расширенный полигон обратно в координаты OpenCV
    std::vector<cv::Point2f> result{};
    result.reserve(solution.front().size());
    for(const auto& pt : solution.front())
    {
        result.emplace_back(float(pt.X), float(pt.Y));
    }

    return result;
}


std::vector<cv::Point2f> TextDetector::orderPointsClockwise(std::vector<cv::Point2f> pts)
{
    if(pts.size() != m_minContourPoints)
    {
        return pts;
    }

    // 1. Сортируем все 4 вершины слева направо, чтобы отделить левую пару углов от правой
    std::sort(pts.begin(), pts.end(), [](const cv::Point2f& a, const cv::Point2f& b) {
        return a.x < b.x;
    });

    std::vector<cv::Point2f> left = { pts.at(0), pts.at(1) };
    std::vector<cv::Point2f> right = { pts.at(2), pts.at(3) };

    // 2. В каждой паре сортируем точки сверху вниз (в OpenCV ось Y направлена вниз)
    std::sort(left.begin(), left.end(), [](const cv::Point2f& a, const cv::Point2f& b) {
        return a.y < b.y;
    });
    std::sort(right.begin(), right.end(), [](const cv::Point2f& a, const cv::Point2f& b) {
        return a.y < b.y;
    });

    // 3. Возвращаем вершины по часовой стрелке: top-left, top-right, bottom-right, bottom-left
    return { left.at(0), right.at(0), right.at(1), left.at(1) };
}


} // end namespace pdm::infrastructure::stamp
