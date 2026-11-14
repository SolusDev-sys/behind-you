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

ImageRect mapToDisplay(const ImageRect& inFrame, ImageSize frame, float originX, float originY,
                       ImageSize displayed) {
    if (frame.width <= 0.0f || frame.height <= 0.0f || displayed.width <= 0.0f ||
        displayed.height <= 0.0f) {
        return {};
    }
    const float sx = displayed.width / frame.width;
    const float sy = displayed.height / frame.height;
    return {originX + inFrame.x * sx, originY + inFrame.y * sy, inFrame.width * sx,
            inFrame.height * sy};
}

}  // namespace behind_you
