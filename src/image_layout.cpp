#include "image_layout.hpp"

#include <algorithm>

namespace behind_you {

ImageSize fitPreservingAspect(float srcWidth, float srcHeight, float availWidth,
                              float availHeight) {
    if (srcWidth <= 0.0f || srcHeight <= 0.0f || availWidth <= 0.0f || availHeight <= 0.0f) {
        return {};
    }
    const float scale = std::min(availWidth / srcWidth, availHeight / srcHeight);
    return {srcWidth * scale, srcHeight * scale};
}

}  // namespace behind_you
