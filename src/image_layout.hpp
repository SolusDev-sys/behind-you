#pragma once

namespace behind_you {

struct ImageSize {
    float width = 0.0f;
    float height = 0.0f;
};

// Largest size with the source aspect ratio that fits inside the available area (letterbox).
// Returns {0, 0} if any dimension is not positive, so callers can skip drawing.
ImageSize fitPreservingAspect(float srcWidth, float srcHeight, float availWidth,
                              float availHeight);

}  // namespace behind_you
