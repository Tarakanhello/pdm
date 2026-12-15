#include "stamp_ocr_engine.h"

namespace pdm::infrastructure::stamp
{

OcrEngine::OcrEngine(std::unique_ptr<TextDetector> detector,
                     std::unique_ptr<TextRecognizer> recognizer)
    : m_detector{ std::move(detector) }
    , m_recognizer{ std::move(recognizer) }
{}




std::vector<TextBox> OcrEngine::run(const cv::Mat& bgrMat)
{
    std::vector<TextBox> result;

    if(isReady())
    {
        result = m_detector->detectTextBoxes(bgrMat);
        m_recognizer->recognizeTextBoxes(bgrMat, result);
    }

    return result;
}




bool OcrEngine::isReady() const noexcept
{
    return m_detector != nullptr
           && m_recognizer != nullptr;
}

} // end namespace pdm::infrastructure::stamp
