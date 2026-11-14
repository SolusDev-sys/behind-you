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

struct ImageRect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

// Maps a rectangle in frame pixels onto the frame as drawn: its top-left at (originX, originY)
// and scaled to `displayed`. Used to draw detection boxes over the preview. Returns an empty
// rect if either size is not positive.
ImageRect mapToDisplay(const ImageRect& inFrame, ImageSize frame, float originX, float originY,
                       ImageSize displayed);

}  // namespace behind_you
