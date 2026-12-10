#ifndef MAT_IMAGE_WRITER_H
#define MAT_IMAGE_WRITER_H

#include <filesystem>

#include <opencv2/core/mat.hpp>

namespace pdm::infrastructure::stamp
{

bool matImageWriter(const cv::Mat& img, const std::filesystem::path& path);

} // end namespace pdm::infrastructure::stamp



#endif // MAT_IMAGE_WRITER_H
