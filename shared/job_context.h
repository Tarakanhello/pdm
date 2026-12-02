#ifndef JOB_CONTEXT_H
#define JOB_CONTEXT_H

#include <cstddef>
#include <functional>

namespace pdm::shared
{
    using ProgressCallback = std::function<void(std::size_t current, std::size_t total)>;

    struct JobContext
    {
        ProgressCallback onProgress{ nullptr };

        JobContext() = default;
        explicit JobContext(ProgressCallback call)
            : onProgress{ call }
        {}

        void operator()(std::size_t current, std::size_t total) const
        {
            reportProgress(current, total);
        }

        void reportProgress(std::size_t current, std::size_t total) const
        {
            if(onProgress)
                onProgress(current, total);
        }
    };
} // end namespace pdm::shared
#endif // JOB_CONTEXT_H
