#include "stamp_decimal_number_parser.h"

#include <algorithm>
#include <cctype>
#include <regex>

#include "diagnostic/logger.h"
#include "stamp_text_utils.h"

namespace pdm::infrastructure::stamp::parsing
{

std::optional<cv::Point2f> DecimalNumberParser::locate(const std::vector<stamp::TextBox>& boxes,
                                                       const cv::Point2f& corner,
                                                       shared::Document& doc) const
{
    float unsetCoord{ -1.0f };                   ///< Маркер ненайденной координаты X или Y.
    cv::Point2f numPos{ 0.0f, unsetCoord };

    // Децимальный номер лежит внутри рамки штампа, левее правой ячейки «Лист» (10 мм)
    const float minY{ corner.y - m_stampMaxHeightPx };
    const float maxY{ corner.y};
    const float minX{ corner.x - m_stampTotalWidthPx };
    const float maxX{ corner.x - m_form2aRightColWidthPx };

    for(const auto& tb : boxes)
    {
        if(tb.text.empty())
        {
            continue;
        }

        const cv::Point2f& topLeft{ tb.box.front() };
        if(topLeft.x < minX || topLeft.x > maxX || topLeft.y < minY || topLeft.y > maxY)
        {
            continue;
        }

        const auto parsedNum{ parse(tb.text) };
        if(!parsedNum.number.empty() && topLeft.y > numPos.y)
        {
            doc.number = parsedNum.number;
            doc.code = parsedNum.code;
            numPos = topLeft;
        }
    }

    if(doc.number.empty())
    {
        shared::diagnostic::Logger::instance().warning("DecimalNumberParser::locate: Decimal number not found.\n");
        return std::nullopt;
    }

    return numPos;
}




DecimalNumberParser::ParsedNumber DecimalNumberParser::parse(const std::string& rawText) const
{
    static const std::regex kBaseNumRegex{ R"((\d{3}\s*\.\s*\d{1,2}\s*\.\s*\d{1,2}\s*\.\s*\d{1,2}\s*\.\s*\d{3}))" };
    static const std::regex kCompactNumRegex{ R"(([\d\.\s]{12,18}))" };
    static const std::regex kWhitespaceRegex{ R"(\s+)" };

    ParsedNumber info{};
    const std::string cleaned{ fixDecimalDigitArtifacts(rawText) };
    std::smatch match{};
    std::string tail{};

    if (std::regex_search(cleaned, match, kBaseNumRegex))
    {
        // 1а. Стандартный формат с разделительными точками
        info.number = std::regex_replace(match.str(1), kWhitespaceRegex, "");
        tail = cleaned.substr(static_cast<size_t>(match.position() + match.length()));
    }
    else if (std::regex_search(cleaned, match, kCompactNumRegex))
    {
        // 1б. Резервный разбор, если OCR проглотил точки между группами (например, "519.111100.001A")
        std::string digitsOnly{};
        for (char c : match.str(1))
        {
            if (std::isdigit(static_cast<unsigned char>(c)))
            {
                digitsOnly += c;
            }
        }

        if (digitsOnly.size() != m_standardDecimalDigits)
        {
            return info;
        }

        info.number = digitsOnly.substr(0, 3) + "." +
                      digitsOnly.substr(3, 2) + "." +
                      digitsOnly.substr(5, 2) + "." +
                      digitsOnly.substr(7, 2) + "." +
                      digitsOnly.substr(9, 3);
        tail = cleaned.substr(static_cast<size_t>(match.position() + match.length()));
    }
    else
    {
        return info;
    }

    // 2. Извлекаем код документа (СБ, ТУ) из конца хвоста
    info.code = extractTrailingDocCode(tail);
    stamp::utils::trimInPlace(tail, " ");
    const size_t spacePos{ tail.find(' ') };
    if(spacePos != std::string::npos)
    {
        tail.erase(spacePos);
    }

    // 3. Нормализуем литеру исполнения (любую кириллическую букву или латинский двойник)
    const std::string suffix{ stamp::utils::normalizeExecutionSuffix(tail, m_nameLatinToCyrillic) };
    if (!suffix.empty())
    {
        info.number += suffix;
    }

    return info;
}




std::string DecimalNumberParser::fixDecimalDigitArtifacts(const std::string& rawText) const
{
    static const std::regex kDotSpacesRegex         { R"(\s*\.\s*)" };
    static const std::regex kColonSeparatorRegex    { R"((\d)\s*[:,;]\s*(\d))" };
    static const std::regex kDotColonArtifactRegex  { R"(\.:|:\.)" };

    // 1. Нормализуем разделители групп (убираем пробелы у точек, меняем ':' и ';' между цифрами на '.')
    std::string s{ std::regex_replace(rawText, kDotSpacesRegex, ".") };
    s = std::regex_replace(s, kColonSeparatorRegex, "$1.$2");
    s = std::regex_replace(s, kDotColonArtifactRegex, ".");

    if (std::count(s.begin(), s.end(), '.') < m_minDecimalDots)
    {
        return s;
    }

    // 2. Находим границу 5-й группы (3 цифры после 4-й точки), чтобы не исказить букву исполнения и код документа
    size_t dots{ 0 };
    size_t afterLastGroup{ 0 };
    for (size_t i{ 0 }; i < s.size(); ++i)
    {
        if (s[i] == '.')
        {
            ++dots;
        }
        if (dots == m_lastDecimalDotIndex)
        {
            size_t digitsCount{ 0 };
            size_t j{ i + 1 };
            while (j < s.size() && digitsCount < m_lastGroupDigitsCount)
            {
                if (s[j] != ' ')
                {
                    ++digitsCount;
                }
                ++j;
            }
            afterLastGroup = j;
            break;
        }
    }

    // 3. Заменяем буквенные двойники цифр строго в пределах цифровой части номера
    const size_t limit{ (afterLastGroup > 0) ? std::min(afterLastGroup, s.size()) : s.size() };
    size_t digitsSeen{ 0 };
    for (size_t i{ 0 }; i < limit; ++i)
    {
        char& ch{ s[i] };
        if (std::isdigit(static_cast<unsigned char>(ch)))
        {
            ++digitsSeen;
            continue;
        }
        if (afterLastGroup == 0 && digitsSeen >= m_standardDecimalDigits)
        {
            break;
        }

        if (ch == ':' || ch == 'I' || ch == 'l' || ch == 'T' || ch == '!')
        {
            ch = '1';
        }
        else if (ch == 'O' || ch == 'o' || ch == 'U' || ch == 'D' || ch == 'Q' || ch == 'C' || ch == 'c')
        {
            ch = '0';
        }
        else if (ch == '$' || ch == 'S')
        {
            ch = '5';
        }
        else if (ch == 'B')
        {
            ch = '8';
        }
    }

    return s;
}




shared::DocumentTypeCode DecimalNumberParser::extractTrailingDocCode(std::string& tail) const
{
    stamp::utils::trimInPlace(tail, " .,-");

    for (const auto& [codeStr, codeEnum] : m_trailingDocCodes)
    {
        if (tail.size() >= codeStr.size() &&
            tail.compare(tail.size() - codeStr.size(), codeStr.size(), codeStr) == 0)
        {
            tail.erase(tail.size() - codeStr.size());
            while (!tail.empty() && tail.back() == ' ')
            {
                tail.pop_back();
            }
            return codeEnum;
        }
    }

    return pdm::shared::DocumentTypeCode::Unknown;
}

} // end namespace pdm::infrastructure::stamp::parsing
