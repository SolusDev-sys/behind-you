#pragma once

#include <opencv2/core.hpp>

#include "latest_slot.hpp"

namespace behind_you {

template <>
struct SlotTraits<cv::Mat> {
    // Deep copy: `out` keeps its buffer between calls once it has the frame size, and never
    // shares the slot's buffer, which the producer swaps back out and overwrites.
    static void copy(const cv::Mat& from, cv::Mat& to) { from.copyTo(to); }
    // An empty frame is never handed out.
    static bool hasContent(const cv::Mat& frame) { return !frame.empty(); }
};

// The newest camera frame. publish() swaps buffers, so once producer and slot both have the
// frame size nothing is allocated per frame.
using FrameSlot = LatestSlot<cv::Mat>;

}  // namespace behind_you
