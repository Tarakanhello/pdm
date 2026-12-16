#include "onnx_stamp_recognizer.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <memory>
#include <regex>
#include <string>
#include <utility>
#include <vector>

#include <opencv2/core/utils/logger.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <clipper.hpp>


#include "stamp_corner_detector.h"
#include "stamp_decimal_number_parser.h"
#include "stamp_image_preparer.h"
#include "stamp_text_detector.h"
#include "stamp_text_recognizer.h"
#include "stamp_text_utils.h"

namespace pdm::infrastructure
{

void OnnxStampRecognizer::setDebugOutput(const std::filesystem::path& baseDir,
                                         bool saveStamp, bool saveLines)
{
    m_debugStampDir.clear();
    m_debugLinesDir.clear();

    if(baseDir.empty())
    {
        return;
    }

    std::error_code ec{};
    if(saveStamp)
    {
        m_debugStampDir = baseDir / "debug_stamp";
        std::filesystem::create_directories(m_debugStampDir, ec);
    }
    if(saveLines)
    {
        m_debugLinesDir = baseDir / "debug_lines";
        std::filesystem::create_directories(m_debugLinesDir, ec);
    }
}




void OnnxStampRecognizer::detectDocumentCode(const std::string& text, pdm::shared::DocumentTypeCode& code)
{
    if(code != pdm::shared::DocumentTypeCode::Unknown)
    {
        return;
    }

    // 1. Проверяем короткие коды документов из единого справочника (исключая чисто цифровой артефакт "05",
    //    который валиден только в конце децимального номера, но опасен в тексте наименования)
    for(const auto& [pattern, docCode] : kTrailingDocCodes)
    {
        if(pattern != "05" && text.find(pattern) != std::string::npos)
        {
            code = docCode;
            return;
        }
    }

    // 2. Проверяем полнотекстовые маркеры в графе наименования
    for(const auto& [keyword, docCode] : kNameDocCodeKeywords)
    {
        if(text.find(keyword) != std::string::npos)
        {
            code = docCode;
            return;
        }
    }
}




std::vector<std::string> OnnxStampRecognizer::loadDictionary(const std::filesystem::path& path) const
{
    std::vector<std::string> keys;
    std::ifstream dictFile(path);
    if(!dictFile.is_open())
    {
        m_logger.error("[OpenCV-DNN] ERROR: Cannot open cyrillic_dict.txt!\n");
        return keys;
    }

    // Формируем словарь символов для CTC-декодирования строго по контракту PaddleOCR:
    // - индекс 0 зарезервирован под служебный blank-токен ("#");
    // - далее идут 517 символов из файла словаря;
    // - последний индекс (518) — символ пробела (" "), который отсутствует в файле как отдельная строка.
    keys.push_back("#");
    std::string line;
    while (std::getline(dictFile, line))
    {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
        {
            line.pop_back();
        }
        if(!line.empty())
        {
            keys.push_back(line);
        }
    }
    keys.push_back(" ");

    m_logger.info(std::format("[OpenCV-DNN] Loaded dictionary keys: {}\n", keys.size()));

    return keys;
}




/**
 * Инициализация выполняется один раз на экземпляр распознавателя.
 * Здесь загружаются две независимые ONNX-модели и словарь символов:
 * det.onnx отвечает за координаты текстовых областей, rec.onnx — за символы.
 * Флаг m_initialized становится true только после успешной подготовки ресурсов.
 */
OnnxStampRecognizer::OnnxStampRecognizer(const std::filesystem::path& modelsDir)
{
    // Отключаем аппаратные SIMD-оптимизации OpenCV (AVX2/SSE4).
    // В связке Windows + MinGW 64-bit векторные инструкции внутри cv::dnn могут
    // вызывать Segmentation Fault из-за несовпадения выравнивания стека (Stack Alignment).
    cv::setUseOptimized(false);

    // Подавляем информационные сообщения OpenCV (INFO/WARNING), оставляя только критические ошибки
    cv::utils::logging::setLogLevel(cv::utils::logging::LOG_LEVEL_ERROR);

    try
    {
        m_logger.info(std::format("[OpenCV-DNN] Initializing models from: {}\n", modelsDir.string()));

        // Загружаем только детектор (DBNet) и распознаватель (PP-OCRv5).
        // Классификатор угла (cls.onnx) не используется, так как сканы чертежей имеют фиксированную ориентацию
        auto detNet{ std::make_unique<cv::dnn::Net>(cv::dnn::readNetFromONNX((modelsDir / "det.onnx").string())) };
        auto recNet{ std::make_unique<cv::dnn::Net>(cv::dnn::readNetFromONNX((modelsDir / "rec.onnx").string())) };
        auto keys{ loadDictionary(modelsDir / "cyrillic_dict.txt") };

        m_initialized = (!detNet->empty() && !recNet->empty() && !keys.empty());

        if(m_initialized)
        {
            m_logger.info("[OpenCV-DNN] ONNX models loaded successfully!\n");
        }

        m_ocr = std::make_unique<stamp::OcrEngine>(
            std::make_unique<stamp::TextDetector>(std::move(detNet)),
            std::make_unique<stamp::TextRecognizer>(std::move(recNet), std::move(keys)));
    }
    catch (const std::exception& e)
    {
        m_logger.error(std::format("[OpenCV-DNN] Init exception: {}\n", e.what()));
        m_initialized = false;
    }
}




/**
 * Извлечение графы наименования. Метод рассматривает только боксы в ожидаемой
 * геометрической области под номером, исправляет типовые OCR-ошибки, отбрасывает
 * служебные надписи и склеивает подходящие строки сверху вниз. Для Form2a
 * наименование не извлекается, поскольку в этой форме такой графы нет.
 */
void OnnxStampRecognizer::extractProductName(const std::vector<stamp::TextBox>& boxes,
                                             const cv::Point2f& numPos,
                                             const cv::Point2f& corner,
                                             stamp::parsing::StampFormType formType,
                                             shared::Document& doc)
{
    // На Форме 2а графа наименования по ГОСТ 2.104 отсутствует
    if(formType == stamp::parsing::StampFormType::Form2a)
    {
        return;
    }

    // Графа наименования ограничена слева рамкой штампа (corner.x - 185 мм),
    // справа — колонкой Лит/Масса/Масштаб (corner.x - 65 мм),
    // сверху — строкой децимального номера, снизу — нижней линией рамки (corner.y)
    const float minX{ numPos.x - kNameLeftFromNumPx };
    const float maxX{ std::min(corner.x - kStampRightColsWidthPx, numPos.x + 300.0f) };
    const float minY{ numPos.y + kNameSearchTopOffsetPx };
    const float maxY{ std::min(numPos.y + kNameMaxHeightFromNumPx, corner.y - kStampBottomEdgeTolPx) };

    std::vector<std::pair<float, std::string>> nameParts{};
    for(const auto& tb : boxes)
    {
        const float bx{ tb.box.front().x };
        const float by{ tb.box.front().y };
        const std::string& line{ tb.text };

        if(line.size() < kMinRawLineLength)
        {
            continue;
        }
        if(bx < minX || bx > maxX || by <= minY || by >= maxY)
        {
            continue;
        }

        std::string cleanedPart{ stamp::utils::cleanRussianName(line, kNameLatinToCyrillic, kNameWordCorrections) };

        detectDocumentCode(cleanedPart, doc.code);

        if (stamp::utils::isDateOrNumberLike(cleanedPart))
        {
            continue;
        }

        if (stamp::utils::isMixedDigitLetterJunk(cleanedPart))
        {
            continue;
        }

        const bool hasCyrillic{ cleanedPart.find('\xD0') != std::string::npos ||
                               cleanedPart.find('\xD1') != std::string::npos };


        if(!hasCyrillic                                               ||
            cleanedPart.size() < kMinCleanedNameBytes                 ||
            ((numPos.x - bx) > 220.0f && cleanedPart.size() <= 8)     ||
            stamp::utils::isStopWord(cleanedPart))
        {
            continue;
        }

        // Отсекаем короткие 2-буквенные обрывки без гласных из левой колонки (например, "мв", "пт", "кб")
        if(cleanedPart.size() <= 4)
        {
            static constexpr std::array<std::string_view, 20> kCyrillicVowels{
                "а", "е", "ё", "и", "о", "у", "ы", "э", "ю", "я",
                "А", "Е", "Ё", "И", "О", "У", "Ы", "Э", "Ю", "Я"
            };
            const bool hasVowel{ std::any_of(kCyrillicVowels.begin(), kCyrillicVowels.end(),
                                            [&cleanedPart](std::string_view v) {
                                                return cleanedPart.find(v) != std::string::npos;
                                            }) };
            if(!hasVowel)
            {
                continue;
            }
        }

        nameParts.emplace_back(by, std::move(cleanedPart));
    }

    std::sort(nameParts.begin(), nameParts.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });

    for(size_t i{ 0 }; i < nameParts.size(); ++i)
    {
        if(i > 0)
        {
            doc.name += " ";
        }
        doc.name += nameParts[i].second;
    }
}




/**
 * Резервный путь чтения цифры из заранее рассчитанной ячейки.
 * В отличие от обычного прохода, здесь ROI задаётся геометрией штампа/заголовка,
 * а не DBNet-боксом. Из изображения подавляются линии таблицы, после чего
 * фрагмент повторно проходит через ту же rec.onnx и parseSheetNumber().
 */
int OnnxStampRecognizer::recognizeRegionNumber(const cv::Mat& bgrMat,
                                               const cv::Rect& roi,
                                               int minSizePx,
                                               bool isForm2aCell,
                                               stamp::TextRecognizer& textRecognizer) const
{
    // Безопасно пересекаем запрошенный прямоугольник с границами изображения штампа
    const cv::Rect validRoi{ roi & cv::Rect(0, 0, bgrMat.cols, bgrMat.rows) };
    if (validRoi.width <= minSizePx || validRoi.height <= minSizePx)
    {
        return 0;
    }

    cv::Mat cellGray{};
    cv::cvtColor(bgrMat(validRoi), cellGray, cv::COLOR_BGR2GRAY);

    // Подавляем длинные горизонтальные и вертикальные линии таблицы внутри ячейки
    cv::Mat inv{};
    cv::bitwise_not(cellGray, inv);
    cv::Mat thresh{};
    cv::threshold(inv, thresh, 128, 255, cv::THRESH_BINARY);

    const int hKernelLen{ std::max(15, validRoi.width / 2) };
    const int vKernelLen{ std::max(15, validRoi.height / 2) };

    cv::Mat hLines{}, vLines{};
    cv::morphologyEx(thresh, hLines, cv::MORPH_OPEN,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(hKernelLen, 1)));
    cv::morphologyEx(thresh, vLines, cv::MORPH_OPEN,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, vKernelLen)));

    cv::Mat linesMask{};
    cv::bitwise_or(hLines, vLines, linesMask);
    cv::dilate(linesMask, linesMask, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));
    cellGray.setTo(255, linesMask);

    cv::Mat cellBgr{};
    cv::cvtColor(cellGray, cellBgr, cv::COLOR_GRAY2BGR);

    cv::Mat paddedCell{};
    cv::copyMakeBorder(cellBgr, paddedCell, 10, 10, 10, 10,
                       cv::BORDER_CONSTANT, cv::Scalar(255, 255, 255));

    const std::string cellText{ textRecognizer.recognizeCrop(paddedCell) };
    return stamp::utils::parseSheetNumber(cellText, isForm2aCell);
}




void OnnxStampRecognizer::findSheetHeaders(const std::vector<stamp::TextBox>& boxes,
                                           const cv::Point2f& numPos,
                                           cv::Point2f& sheetHeaderPos,
                                           cv::Point2f& totalHeaderPos,
                                           bool& sheetFound,
                                           bool& totalFound,
                                           shared::Document& doc)
{
    for (const auto& tb : boxes)
    {
        const float bx{ tb.box.front().x };
        const float by{ tb.box.front().y };
        if (bx <= numPos.x + kSheetHeaderMinOffsetX || by < numPos.y - kSheetHeaderTopToleranceY)
        {
            continue;
        }

        std::string currentSheetPart{ tb.text };

        // 1. Сначала ищем «Листов» и отсекаем правую часть строки, если оба заголовка склеились
        for (const auto kw : kTotalSheetsKeywords)
        {
            const size_t pos{ tb.text.find(kw) };
            if (pos != std::string::npos)
            {
                totalHeaderPos = { bx, by };
                const std::string tail{ tb.text.substr(pos + kw.size()) };
                const int inlineTotal{ stamp::utils::parseSheetNumber(tail, false) };

                if (inlineTotal > 0 && inlineTotal < kMaxReasonableTotalSheets)
                {
                    doc.totalSheets = inlineTotal;
                    totalFound = true;
                }

                // Оставляем только левую часть до слова «Листов» для поиска «Лист»
                currentSheetPart = tb.text.substr(0, pos);
                break;
            }
        }

        // 2. В оставшейся (или исходной) строке ищем «Лист» и его цифру
        int inlineSheet{ 0 };
        if (!currentSheetPart.empty() &&
            stamp::utils::matchKeywordAndExtractTail(currentSheetPart, kCurrentSheetKeywords, inlineSheet))
        {
            sheetHeaderPos = { bx, by };
            if (!sheetFound && inlineSheet > 0 && inlineSheet < kMaxReasonableSheetNumber)
            {
                doc.sheet = inlineSheet;
                sheetFound = true;
            }
        }
    }
}




std::optional<int> OnnxStampRecognizer::findValueNearHeader(const std::vector<stamp::TextBox>& boxes,
                                                            const cv::Point2f& headerPos,
                                                            float minRightOffsetX,
                                                            float maxRightOffsetX,
                                                            bool isForm2aCell,
                                                            int maxValidValue)
{
    if (headerPos.x <= 0.0f)
    {
        return std::nullopt;
    }

    for (const auto& tb : boxes)
    {
        const float bx{ tb.box.front().x };
        const float by{ tb.box.front().y };

        const bool isBelow{ std::abs(bx - headerPos.x) < kCellBelowMaxOffsetX &&
                           by > headerPos.y + kCellBelowMinOffsetY &&
                           by < headerPos.y + kCellBelowMaxOffsetY };

        const bool isRight{ std::abs(by - headerPos.y) < kCellRightMaxOffsetY &&
                           bx > headerPos.x + minRightOffsetX &&
                           bx < headerPos.x + maxRightOffsetX };

        if (isBelow || isRight)
        {
            const int val{ stamp::utils::parseSheetNumber(tb.text, isForm2aCell) };
            if (val > 0 && val < maxValidValue)
            {
                return val;
            }
        }
    }

    return std::nullopt;
}




void OnnxStampRecognizer::findSheetValuesInBoxes(const std::vector<stamp::TextBox>& boxes,
                                                 const cv::Point2f& sheetHeaderPos,
                                                 const cv::Point2f& totalHeaderPos,
                                                 bool isForm2a,
                                                 bool& sheetFound,
                                                 bool& totalFound,
                                                 shared::Document& doc)
{
    if (!sheetFound)
    {
        if (const auto val{ findValueNearHeader(boxes, sheetHeaderPos,
                                               kSheetRightMinOffsetX, kSheetRightMaxOffsetX,
                                               isForm2a, kMaxReasonableSheetNumber) })
        {
            doc.sheet = *val;
            sheetFound = true;
        }
    }

    if (!totalFound)
    {
        if (const auto val{ findValueNearHeader(boxes, totalHeaderPos,
                                               kTotalRightMinOffsetX, kTotalRightMaxOffsetX,
                                               false, kMaxReasonableTotalSheets) })
        {
            doc.totalSheets = *val;
            totalFound = true;
        }
    }
}




/**
 * Координатор извлечения нумерации листов.
 * Последовательность попыток: найти слова-заголовки «Лист»/«Листов» ->
 * извлечь число из того же или соседнего stamp::TextBox -> если значение не найдено,
 * распознать рассчитанную ячейку напрямую. Конкретные ROI зависят от формы штампа.
 */
void OnnxStampRecognizer::extractSheetNumbers(const cv::Mat& bgrMat,
                                              const std::vector<stamp::TextBox>& boxes,
                                              const cv::Point2f& corner,
                                              stamp::parsing::StampFormType formType,
                                              shared::Document& doc,
                                              stamp::TextRecognizer& textRecognizer)
{
    const bool isForm2a{ formType == stamp::parsing::StampFormType::Form2a };

    cv::Point2f sheetHeaderPos{ kUnsetCoord, kUnsetCoord };
    cv::Point2f totalHeaderPos{ kUnsetCoord, kUnsetCoord };

    // На Форме 1 и 2 (первый лист) текущий лист по ГОСТ 2.104 всегда равен 1
    bool sheetFound{ !isForm2a };
    bool totalFound{ false };

    // 1. Ищем заголовки «Лист» и «Листов» строго в правой колонке штампа от corner
    const cv::Point2f stampTopLeft{ corner.x - kStampRightColsWidthPx, corner.y - kStampMaxHeightPx };
    findSheetHeaders(boxes, stampTopLeft, sheetHeaderPos, totalHeaderPos, sheetFound, totalFound, doc);

    // 2. Ищем значения в соседних боксах (снизу для Формы 2/2а или справа для Формы 1)
    findSheetValuesInBoxes(boxes, sheetHeaderPos, totalHeaderPos, isForm2a, sheetFound, totalFound, doc);

    recognizeSheetNumbersInCells(bgrMat, corner, formType,
                                 sheetHeaderPos, totalHeaderPos,
                                 sheetFound, totalFound, doc,
                                 textRecognizer);
}




/**
 * Прямое распознавание ячеек — резерв после анализа текстовых боксов.
 * Здесь вычисляются прямоугольники для цифр с учётом Form1/Form2/Form2a.
 * Каждая область передаётся в recognizeRegionNumber(), который повторно
 * использует rec.onnx. Для Form2a в конце предусмотрено значение по умолчанию.
 */
void OnnxStampRecognizer::recognizeSheetNumbersInCells(const cv::Mat& bgrMat,
                                                       const cv::Point2f& corner,
                                                       stamp::parsing::StampFormType formType,
                                                       const cv::Point2f& sheetHeaderPos,
                                                       const cv::Point2f& totalHeaderPos,
                                                       bool sheetFound,
                                                       bool totalFound,
                                                       shared::Document& doc,
                                                       stamp::TextRecognizer& textRecognizer)
{
    constexpr int kDefaultSheetNumber{ 1 };
    const bool isForm2a{ formType == stamp::parsing::StampFormType::Form2a };

    if(!sheetFound)
    {
        if(isForm2a)
        {
            // На Форме 2а ячейка номера листа всегда в самом правом нижнем углу рамки (ширина 10 мм)
            const cv::Rect cornerRoi{
                static_cast<int>(corner.x) - kForm2aSheetCellOffsetX,
                static_cast<int>(corner.y) - kForm2aSheetCellOffsetY,
                kForm2aSheetCellW,
                kForm2aSheetCellH
            };
            const int val{ recognizeRegionNumber(bgrMat, cornerRoi, kMinForm2aCropSizePx, true, textRecognizer) };
            if(val > kDefaultSheetNumber && val < kMaxReasonableSheetNumber)
            {
                doc.sheet = val;
                sheetFound = true;
            }
        }
        else if(sheetHeaderPos.x > 0.0f)
        {
            const cv::Rect belowRoi{
                static_cast<int>(sheetHeaderPos.x) - kDirectBelowLeftPadX,
                static_cast<int>(sheetHeaderPos.y) + kDirectBelowShiftY,
                kDirectBelowCropW,
                kDirectBelowCropH
            };
            const int val{ recognizeRegionNumber(bgrMat, belowRoi, kMinValidCropSizePx, false, textRecognizer) };
            if(val > 0 && val < kMaxReasonableSheetNumber)
            {
                doc.sheet = val;
                sheetFound = true;
            }
        }
    }

    if(!totalFound && !isForm2a)
    {
        int val{ 0 };
        if(formType == stamp::parsing::StampFormType::Form1 && totalHeaderPos.x > 0.0f)
        {
            // На Форме 1 цифра общего количества листов стоит справа от слова «Листов»
            const cv::Rect rightRoi{
                static_cast<int>(totalHeaderPos.x) + kDirectTotalRightShiftX,
                static_cast<int>(totalHeaderPos.y) - kDirectRightTopPadY,
                kDirectRightCropW + 25,
                kDirectRightCropH + 10
            };
            val = recognizeRegionNumber(bgrMat, rightRoi, kMinValidCropSizePx, false, textRecognizer);
        }

        if(val <= 0 || val >= kMaxReasonableTotalSheets)
        {
            // На Форме 2 (спецификации) или если заголовок не найден — берём ячейку снизу
            const int totalCellX{ (totalHeaderPos.x > 0.0f)
                                     ? (static_cast<int>(totalHeaderPos.x) - kDirectBelowLeftPadX)
                                     : (static_cast<int>(corner.x) - kForm12TotalCellOffsetX) };
            const int totalCellY{ (totalHeaderPos.y > 0.0f)
                                     ? (static_cast<int>(totalHeaderPos.y) + kDirectBelowShiftY)
                                     : (static_cast<int>(corner.y) - kForm2TotalCellOffsetY) };

            const cv::Rect totalRoi{ totalCellX, totalCellY, kForm12CellCropW, kForm12CellCropH };
            val = recognizeRegionNumber(bgrMat, totalRoi, kMinValidCropSizePx, true, textRecognizer);
        }

        if(val > 0 && val < kMaxReasonableTotalSheets)
        {
            doc.totalSheets = val;
            totalFound = true;
        }
    }

    if(isForm2a && !sheetFound)
    {
        doc.sheet = kMinFallbackForm2aSheet;
    }
}




/**
 * Главный сценарий одного распознавания. Метод оркестрирует этапы, но делегирует
 * обработку изображения, работу нейросетей и разбор строк специализированным
 * функциям класса. Порядок вызовов ниже является фактическим порядком конвейера.
 */
std::optional<shared::Document> OnnxStampRecognizer::recognize(const std::filesystem::path& imagePath)
{
    if(!m_initialized)
    {
        m_logger.error("[OpenCV-DNN] ERROR: Recognizer is not initialized.\n");
        return std::nullopt;
    }

    try
    {
        m_logger.info(std::format("[OpenCV-DNN] 1. Start recognizing: {}\n", imagePath.string()));

        // Этап 1. Подготовить единый кроп штампа и координаты его правого нижнего угла.

        stamp::StampImagePreparer imagePreparer{
                            std::make_unique<stamp::StampCornerDetector>(m_debugLinesDir),
                            m_debugStampDir };

        const auto [bgrMat, cornerPoint] { imagePreparer.getStampImage(imagePath) };
        if(bgrMat.empty())
        {
            return std::nullopt;
        }

        // Этап 2. DBNet находит только области текста; пустой результат останавливает конвейер.
        // Этап 3. rec.onnx читает содержимое каждой области; строки сохраняются в boxes[].text.
        auto boxes{ m_ocr->run(bgrMat) };
        if(boxes.empty())
        {
            return std::nullopt;
        }

        // Этап 4. Создать результат с начальными значениями нумерации листов.
        shared::Document doc{};
        doc.sheet = 1;
        doc.totalSheets = 1;


        // Этап 5. Найти основной децимальный номер и извлечь код документа.
        stamp::parsing::DecimalNumberParser parser{ kNameLatinToCyrillic, kTrailingDocCodes };

        const auto numPos{ parser.locate(boxes, cornerPoint, doc) };

        if(!numPos.has_value())
        {
            return std::nullopt;
        }

        // Этап 6. По положению номера определить компоновку основной надписи.
        const stamp::parsing::StampFormType formType{ stamp::parsing::detectStampForm(numPos->y, cornerPoint.y) };

        // Этапы 7–8. Извлечь наименование и нумерацию листов с учётом выбранной формы.
        extractProductName(boxes, *numPos, cornerPoint, formType, doc);
        extractSheetNumbers(bgrMat, boxes, cornerPoint, formType, doc, m_ocr->recognizer());

        m_logger.info(std::format("[OpenCV-DNN] PARSED -> Form: {} | Number: [{}] | Name: [{}] | Sheet: {}/{}\n",
                   static_cast<int>(formType),
                   doc.number,
                   doc.name,
                   doc.sheet,
                   doc.totalSheets));

        // Этап 9. Номер обязателен всегда; наименование обязательно только для Form1/Form2.
        if(doc.number.empty() || (formType != stamp::parsing::StampFormType::Form2a && doc.name.empty()))
        {
            m_logger.warning("OnnxStampRecognizer::recognize: Failed to parse text.\n");
            return std::nullopt;
        }

        return doc;
    }
    catch(const std::exception& e)
    {
        m_logger.error(std::format("OnnxStampRecognizer::recognize: Error: {}\n", e.what()));
        return std::nullopt;
    }
}

} // namespace pdm::infrastructure
