#ifndef IMAGE_H
#define IMAGE_H

#include <cctype>
#include <filesystem>
#include <optional>
#include <vector>



namespace pdm::infrastructure::stamp
{

/**
 * @brief Класс для работы с изображением: загрузка, поворот, обрезка и сохранение.
 *
 * @details Использует библиотеку stb для работы с форматами изображений и
 * обеспечивает безопасное управление памятью (RAII) без использования сырых указателей.
 */
class Image final
{
private:
    std::vector<unsigned char> m_image{};   ///< Сырые пиксельные данные (R, G, B, R, G, B...).
    int m_width{};                          ///< Ширина изображения в пикселях.
    int m_height{};                         ///< Высота изображения в пикселях.
    int m_channels{};                       ///< Количество цветовых каналов (например, 3 для RGB, 4 для RGBA).

    std::optional<double> m_dpiX{};         ///< Горизонтальное разрешение исходного изображения в DPI.
    std::optional<double> m_dpiY{};         ///< Вертикальное разрешение исходного изображения в DPI.

    std::filesystem::path m_sourcePath{};   ///< Исходный путь к файлу (для перезаписи или перезагрузки).

public:
    Image() = default;

    Image(const std::vector<unsigned char>& image, int width, int height, int channels,
          std::optional<double> dpiX,
          std::optional<double> dpiY)
        : m_image{ image }, m_width{ width }, m_height{ height }, m_channels{ channels }
        , m_dpiX{ dpiX }
        , m_dpiY{ dpiY }
    {}

    /**
     * @brief Конструктор, создающий объект изображения из файла.
     * @param path Путь к файлу изображения.
     * @throws std::runtime_error Если файл не найден, пуст или поврежден.
     */
    explicit Image(const std::filesystem::path& path);

    /// @brief Получить ширину изображения.
    int width()     const noexcept { return m_width; }

    /// @brief Получить высоту изображения.
    int height()    const noexcept { return m_height; }

    /// @brief Получить количество цветовых каналов.
    int channels()  const noexcept { return m_channels; }

    /// @brief Получить горизонтальное разрешение исходного изображения в DPI, если оно задано.
    std::optional<double> dpiX() const noexcept { return m_dpiX; }

    /// @brief Получить вертикальное разрешение исходного изображения в DPI, если оно задано.
    std::optional<double> dpiY() const noexcept { return m_dpiY; }



    /**
     * @brief Вырезает прямоугольную область из изображения и сохраняет её.
     *
     * @param cropX Координата X левого верхнего угла вырезаемой области.
     * @param cropY Координата Y левого верхнего угла вырезаемой области.
     * @param cropW Ширина вырезаемой области.
     * @param cropH Высота вырезаемой области.
     * @param out Необязательный путь для сохранения. Если не указан, перезаписывает исходный файл.
     * @throws std::runtime_error Если координаты выходят за пределы изображения.
     */
    void crop(int cropX, int cropY, int cropW, int cropH,
              std::optional<std::filesystem::path> out = std::nullopt);



    /**
     * @brief Возвращает новый объект Image, являющийся вырезанной областью текущего.
     *
     * @param cropX Координата X левого верхнего угла.
     * @param cropY Координата Y левого верхнего угла.
     * @param cropW Ширина области.
     * @param cropH Высота области.
     * @return Новый объект Image.
     * @throws std::runtime_error Если координаты выходят за пределы изображения.
     */
    Image getPartOfImage(int cropX, int cropY, int cropW, int cropH) const;



    /**
     * @brief Проверяет, содержит ли объект валидные данные изображения.
     */
    explicit operator bool() const noexcept { return !m_image.empty(); }



    /**
     * @brief Получить сырой указатель на начало пиксельных данных.
     * @return Указатель на массив байтов.
     * @throws std::runtime_error Если изображение пустое.
     */
    const unsigned char* get() const;



    /**
     * @brief Сохраняет изображение на диск в формате, определяемом расширением файла.
     *
     * @param target Целевой путь. Если пустой, используется исходный путь (m_sourcePath).
     * @throws std::runtime_error Если путь пуст или произошла ошибка записи.
     */
    void save(const std::filesystem::path& target = {}) const;


    /**
     * @brief Конвертирует текущее изображение в формат JPEG в памяти.
     *
     * @param quality Качество сжатия (от 0 до 100).
     * @return Вектор байтов, содержащий сжатое JPEG-изображение.
     */
    std::vector<unsigned char> convertToJpeg(int quality) const;


private:
    /**
     * @brief Загружает изображение из файла в память, обрабатывая EXIF-ориентацию.
     * @param path Путь к файлу.
     * @throws std::runtime_error При ошибках чтения или декодирования.
     */
    void loadFromPath(const std::filesystem::path& path);



    /**
     * @brief Callback-функция для stb_image_write для записи в память (вместо файла).
     * @param context Указатель на вектор, куда пишутся байты.
     * @param data Указатель на сжатые данные.
     * @param size Размер данных.
     */
    static void appendToBuffer(void* context, void* data, int size);



    /**
     * @brief Ищет в JPEG-файле тег EXIF Orientation (ориентация).
     * @param data Буфер с сырыми байтами файла.
     * @return Значение от 1 до 8 (1 - норма, 3 - 180 градусов, 6 - 90 CW, 8 - 90 CCW).
     */
    static int getExifOrientation(const std::vector<unsigned char>& data);



    /**
     * @brief Кодирует пиксели в формат файла и безопасно записывает на диск.
     *
     * @details Использует паттерн "атомарной записи": сначала данные пишутся во временный
     * файл (target.tmp), и только при успехе он переименовывается в целевой. Это
     * защищает от порчи файла при внезапном отключении питания.
     *
     * @param target Путь к целевому файлу.
     * @param w Ширина изображения.
     * @param h Высота изображения.
     * @param c Количество каналов.
     * @param imageInVec Вектор с пиксельными данными.
     */
    static void saveToPath(const std::filesystem::path& target,
                           int w, int h, int c,
                           const std::vector<unsigned char>& imageInVec);



    /**
     * @brief Перезагружает изображение с диска (сбрасывает изменения в памяти).
     */
    void reloadFromDisk() { *this =  Image{ m_sourcePath }; }



    /**
     * @brief Физически поворачивает изображение в памяти согласно значению EXIF.
     * @param orientation Ориентация (1 - норма, 3 - 180, 6 - 90 CW, 8 - 90 CCW).
     */
    void applyOrientation(int orientation);
};

} // end namespace pdm::infrastructure


#endif // IMAGE_H
