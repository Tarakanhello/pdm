#ifndef STAMP_TEXT_UTILS_H
#define STAMP_TEXT_UTILS_H

#include <span>
#include <string>
#include <string_view>
#include <utility>



namespace pdm::infrastructure::stamp::utils
{



/**
 * @brief Очищает распознанное наименование изделия от латинских двойников и типовых ошибок OCR.
 * @param s Сырая строка наименования.
 * @return Нормализованное кириллическое наименование.
 */
std::string cleanRussianName(std::string s,
                             std::span<const std::pair<std::string_view, std::string_view>> nameLatinToCyrillic,
                             std::span<const std::pair<std::string_view, std::string_view>> nameWordCorrections);


// Отсеивает фрагменты, которые по сути являются датой, номером или их шумовым
// огрызком: цифр >= 2 и при этом кириллических букв <= 2. Такие блоки не должны
// попадать в наименование, даже если OCR выдал в них отдельные кириллические
// гомоглифы ('О' вместо '0', 'С' вместо '(', 'З' вместо '3' и т.п.).
bool isDateOrNumberLike(const std::string& s);


// Короткий обрывок, начинающийся с цифры и содержащий кириллицу
// (например, "0гу", "2отв", "1ов", "3го"), — это, как правило, шум
// из соседней графы штампа или остаток от линии рамки, а не часть
// наименования. Осмысленные обозначения ("10ХСНД", "20ХН3А") длиннее
// и порог не проходят; материал же всё равно отсекается через
// isStopWord() по маркеру "ГОСТ".
bool isMixedDigitLetterJunk(const std::string& s);


/**
 * @brief Проверяет, является ли строка служебной надписью штампа или рамки, не относящейся к наименованию.
 * @param s Проверяемая строка текста.
 * @return `true`, если строка содержит стоп-слово и должна быть проигнорирована.
 */
bool isStopWord(const std::string& s);


/**
 * @brief Проверяет наличие одного из ключевых слов в строке и извлекает число из её остатка.
 *
 * @details Используется для поиска заголовков граф «Лист» и «Листов» (с учётом типовых
 * OCR-искажений) и одновременного извлечения цифры, если детектор объединил слово
 * заголовка и значение в один текстовый блок (например, `"Листов 1"`).
 *
 * @param text Распознанный текст проверяемого блока.
 * @param keywords Набор допустимых вариантов написания ключевого слова.
 * @param outTrailingNumber Выходной параметр для числа, извлечённого после ключевого слова (или `0`, если числа нет).
 * @return `true`, если одно из ключевых слов найдено в строке; иначе `false`.
 */
bool matchKeywordAndExtractTail(const std::string& text,
                                std::span<const std::string_view> keywords,
                                int& outTrailingNumber);


/**
 * @brief Нормализует литеру исполнения децимального номера (латинские двойники и строчную кириллицу в заглавную кириллицу).
 * @param rawSuffix Хвостовая строка после отсечения номера и кода документа.
 * @return Заглавная кириллическая буква в UTF-8 или пустая строка, если символ не является валидной литерой.
 */
std::string normalizeExecutionSuffix(std::string_view rawSuffix,
                                     std::span<const std::pair<std::string_view, std::string_view>> nameLatinToCyrillic);


/**
 * @brief Извлекает целочисленный номер листа или общее количество листов из строки ячейки.
 * @param raw Распознанный текст ячейки «Лист» или «Листов».
 * @param isForm2aCell Признак узкой ячейки Формы 2а для фильтрации вертикальных линий рамки.
 * @return Распознанное число больше нуля или `0`, если значение невалидно.
 */
int parseSheetNumber(const std::string& raw, bool isForm2aCell = false);


/**
 * @brief Заменяет все вхождения подстроки `from` на `to` в переданной строке.
 * @param s Изменяемая строка.
 * @param from Искомая подстрока.
 * @param to Подстрока замены.
 */
void replaceAll(std::string& s, std::string_view from, std::string_view to);


/**
 * @brief Удаляет указанные символы с начала и конца переданной строки на месте.
 * @param s Изменяемая строка.
 * @param chars Набор символов для удаления (по умолчанию — пробелы).
 */
void trimInPlace(std::string& s, std::string_view chars = " ");





} // end namespace pdm::infrastructure::stamp::utils

#endif // STAMP_TEXT_UTILS_H
