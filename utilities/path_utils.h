#ifndef PATH_UTILS_H
#define PATH_UTILS_H

#include <filesystem>
#include <string>

namespace pdm::utilities
{

    inline std::string pathToUtf8(const std::filesystem::path& path)
    {
        const auto u8{ path.u8string() };
        return std::string{ reinterpret_cast<const char*>(u8.data()), u8.size() };
    }


    inline std::filesystem::path utf8ToPath(std::string_view utf8Str)
    {
        std::u8string_view u8View{ reinterpret_cast<const char8_t*>(utf8Str.data()), utf8Str.size() };
        return std::filesystem::path{ u8View };
    }

} // end namespace pdm::utilities

#endif // PATH_UTILS_H
