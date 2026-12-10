#include "mat_image_writer.h"

#include <fstream>
#include <vector>

#include <opencv2/imgcodecs.hpp>

#include "path_utils.h"

bool pdm::infrastructure::stamp::matImageWriter(const cv::Mat& img, const std::filesystem::path& path)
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
