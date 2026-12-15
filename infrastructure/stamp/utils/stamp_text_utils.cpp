#include "stamp_text_utils.h"


#include <cctype>
#include <cstddef>


namespace pdm::infrastructure::stamp::utils
{



std::string cleanRussianName(std::string s,
                             std::span<const std::pair<std::string_view, std::string_view>> nameLatinToCyrillic,
                             std::span<const std::pair<std::string_view, std::string_view>> nameWordCorrections)
{
    for (const auto& [lat, cyr] : nameLatinToCyrillic)
    {
        replaceAll(s, lat, cyr);
    }

    for (const auto& [typo, fixed] : nameWordCorrections)
    {
        replaceAll(s, typo, fixed);
    }

    // Заменяем цифру '3' между кириллическими буквами на 'з' (частая ошибка OCR: "Въе3д" -> "Въезд")
    for(std::size_t i{ 2 }; i + 2 < s.size(); ++i)
    {
        if(s[i] == '3' &&
            static_cast<unsigned char>(s[i - 2]) >= 0xD0 &&
            static_cast<unsigned char>(s[i + 1]) >= 0xD0)
        {
            s.replace(i, 1, "з");
        }
    }

    trimInPlace(s, ".,:;!?*- |\\/[]\"<>");

    // Отсекаем прилипший к вертикальной линии рамки артефакт ('0', '1') в конце кириллического слова
    while (s.size() > 4 && (s.back() == '0' || s.back() == '1'))
    {
        const unsigned char prevByte{ static_cast<unsigned char>(s[s.size() - 2]) };
        // В UTF-8 второй байт кириллической буквы всегда в диапазоне [0x80..0xBF]
        if (prevByte >= 0x80 && prevByte <= 0xBF)
        {
            s.pop_back();
        }
        else
        {
            break;
        }
    }

    return s;
}




bool isDateOrNumberLike(const std::string& s)
{
    int digits{ 0 };
    int cyrillic{ 0 };

    for (std::size_t i{ 0 }; i < s.size(); )
    {
        const auto c{ static_cast<unsigned char>(s[i]) };
        if (c < 0x80)
        {
            if (std::isdigit(c))
            {
                ++digits;
            }
            ++i;
        }
        else if ((c == 0xD0 || c == 0xD1) && (i + 1) < s.size())
        {
            ++cyrillic;
            i += 2;
        }
        else
        {
            ++i;
        }
    }

    return digits >= 2 && cyrillic <= 2;
}




bool isMixedDigitLetterJunk(const std::string& s)
{
    if (s.size() < 3 || s.size() > 6)
    {
        return false;
    }
    if (!std::isdigit(static_cast<unsigned char>(s.front())))
    {
        return false;
    }
    return s.find('\xD0') != std::string::npos ||
           s.find('\xD1') != std::string::npos;
}




bool isStopWord(const std::string& s)
{
    // Короткие одиночные заголовки графы «Дата» (проверяем только короткие строки, чтобы не задеть обычные слова)
    if(s.size() <= 10)
    {
        if(s.find("Дата") != std::string::npos  ||
            s.find("Цата") != std::string::npos ||
            s.find("Цота") != std::string::npos ||
            s.find("Лата") != std::string::npos ||
            s.find("Lота") != std::string::npos ||
            s.find("Dота") != std::string::npos ||
            s.find("loma") != std::string::npos ||
            s.find("lomo") != std::string::npos ||
            s.find("Дoma") != std::string::npos ||
            s.find("1ата") != std::string::npos ||
            s.find("1amа") != std::string::npos ||
            s.find("1am")  != std::string::npos ||
            s.find("Лamd") != std::string::npos ||
            s.find("Латd") != std::string::npos ||
            s.find("!oma") != std::string::npos ||
            s.find("lатd") != std::string::npos ||
            s.find("lamd") != std::string::npos ||
            s.find("amа]") != std::string::npos ||
            s.find("dатd") != std::string::npos ||
            s.find("lата") != std::string::npos ||
            s.find("отg") != std::string::npos ||
            s.find("1в.с7Х") != std::string::npos ||
            s.find("ота") != std::string::npos ||
            s.find("ДчтгТ") != std::string::npos ||
            s.find("ДатдІ") != std::string::npos ||
            s == "ит" || s == "ата" || s == "Аит" || s == "Лит" || s == "ао" || s == "оа")
        {
            return true;
        }
    }

    return s.find("чертеж") != std::string::npos ||
           s.find("черпеж") != std::string::npos ||
           s.find("Копиров") != std::string::npos ||
           s.find("Копироб") != std::string::npos ||
           s.find("Копиаов") != std::string::npos ||
           s.find("Конивоб") != std::string::npos ||
           s.find("Формат") != std::string::npos  ||
           s.find("Фопмот") != std::string::npos  ||
           s.find("Сборочн") != std::string::npos ||
           s.find("Соорочн") != std::string::npos ||
           s.find("чертеж") != std::string::npos  ||
           s.find("ГОСТ") != std::string::npos    ||
           s.find("Масса") != std::string::npos   ||
           s.find("Масштаб") != std::string::npos;
}




std::string normalizeExecutionSuffix(std::string_view rawSuffix,
                                     std::span<const std::pair<std::string_view, std::string_view>> nameLatinToCyrillic)
{
    if (rawSuffix.size() == 1)
    {
        const char upper{ static_cast<char>(std::toupper(static_cast<unsigned char>(rawSuffix[0]))) };

        // В литере исполнения латинская 'B' соответствует кириллической 'Б', а 'G' или 'R' — 'Г'
        if (upper == 'B')
        {
            return "Б";
        }
        if (upper == 'G' || upper == 'R' || upper == 'F' || upper == '?')
        {
            return "Г";
        }

        // Остальные латинские двойники (А, С, Е, Н, К, М, О, Р, Т, Х) берём из единого справочника
        const std::string_view key{ &upper, 1 };
        for (const auto& [lat, cyr] : nameLatinToCyrillic)
        {
            if (lat == key && lat != "W")
            {
                return std::string(cyr);
            }
        }

        return "";
    }

    // Если это одиночная кириллическая буква в UTF-8 (2 байта) — приводим к заглавному регистру (например, 'г' -> 'Г')
    constexpr std::size_t kUtf8CyrillicCharBytes{ 2 };   ///< Размер одной кириллической буквы в кодировке UTF-8.

    if (rawSuffix.size() == kUtf8CyrillicCharBytes && (rawSuffix[0] == '\xD0' || rawSuffix[0] == '\xD1'))
    {
        std::string res(rawSuffix.data(), rawSuffix.size());
        const auto b0{ static_cast<unsigned char>(res[0]) };
        const auto b1{ static_cast<unsigned char>(res[1]) };

        if (b0 == 0xD0 && b1 >= 0xB0 && b1 <= 0xBF)
        {
            // 'а' (D0 B0) .. 'п' (D0 BF) -> 'А' (D0 90) .. 'П' (D0 9F)
            res[1] = static_cast<char>(b1 - 0x20);
        }
        else if (b0 == 0xD1 && b1 >= 0x80 && b1 <= 0x8F)
        {
            // 'р' (D1 80) .. 'я' (D1 8F) -> 'Р' (D0 A0) .. 'Я' (D0 AF)
            res[0] = '\xD0';
            res[1] = static_cast<char>(b1 + 0x20);
        }
        else if (b0 == 0xD1 && b1 == 0x91)
        {
            // 'ё' (D1 91) -> 'Ё' (D0 81)
            res[0] = '\xD0';
            res[1] = '\x81';
        }
        return res;
    }

    // Поддержка суффиксов вида "/1", "/2" (в имени файла Windows символ '/' заменяется на '-')
    if (rawSuffix.size() == 2 && rawSuffix[0] == '/' &&
        std::isdigit(static_cast<unsigned char>(rawSuffix[1])))
    {
        return std::string{ '_' } + rawSuffix[1];
    }

    return "";
}




bool matchKeywordAndExtractTail(const std::string& text,
                                std::span<const std::string_view> keywords,
                                int& outTrailingNumber)
{
    for (const auto& kw : keywords)
    {
        const size_t pos{ text.find(kw) };
        if (pos != std::string::npos)
        {
            const std::string tail{ text.substr(pos + kw.size()) };
            outTrailingNumber = parseSheetNumber(tail, false);
            return true;
        }
    }
    return false;
}




int parseSheetNumber(const std::string& raw, bool isForm2aCell)
{
    if(raw.find('A') != std::string::npos || raw.find("А") != std::string::npos ||
        raw.find("340") != std::string::npos || raw.find("310") != std::string::npos)
    {
        return 0;
    }

    std::string s{ raw };
    trimInPlace(s, "Il|/ ]");

    // Извлекаем цифры номера листа и восстанавливаем типовые визуальные двойники OCR
    std::string digits;
    for(char c : s)
    {
        if(std::isdigit(static_cast<unsigned char>(c)))
        {
            digits += c;
        }
        else if(c == 'O' || c == 'o' || c == 'D')
        {
            // Овальные контуры латинских букв часто возникают вместо нуля в двузначных номерах (например, 10, 20)
            digits += '0';
        }
        else if(c == 'B')
        {
            // Заглавная латинская 'B' (или кириллическая 'В') — характерный двойник цифры '8' при низком контрасте скана
            digits += '8';
        }
    }

    if(isForm2aCell && digits.size() == 2 && digits.front() == '1' && digits[1] >= '2' && digits[1] <= '9')
    {
        digits.erase(digits.begin());
    }
    else if(isForm2aCell && digits.size() == 2 && digits.back() == '1' && digits[0] >= '2' && digits[0] <= '9')
    {
        digits.pop_back();
    }

    if(digits.empty())
    {
        return 0;
    }

    try
    {
        return std::stoi(digits);
    }
    catch (...)
    {
        return 0;
    }
}





void replaceAll(std::string& s, std::string_view from, std::string_view to)
{
    if(from.empty())
    {
        return;
    }

    std::size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos)
    {
        s.replace(pos, from.length(), to);
        pos += to.length();
    }
}




void trimInPlace(std::string& s, std::string_view chars)
{
    const std::size_t first{ s.find_first_not_of(chars) };
    if (first == std::string::npos)
    {
        s.clear();
        return;
    }

    const std::size_t last{ s.find_last_not_of(chars) };
    s.erase(last + 1);
    s.erase(0, first);
}

} // end namespace pdm::infrastructure::stamp::utils
