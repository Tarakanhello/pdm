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
        std::u8string u8str;
        u8str.resize(utf8Str.size());

        for(std::size_t i{ 0 }; i < utf8Str.size(); ++i)
        {
            u8str[i] = static_cast<char8_t>(static_cast<unsigned char>(utf8Str[i]));
        }

        return std::filesystem::path{ u8str };
    }

} // end namespace pdm::utilities

#endif // PATH_UTILS_H
