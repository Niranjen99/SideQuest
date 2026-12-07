#include "sidequest/geometry.h"

#include <algorithm>

namespace sidequest {

Zone hit_test(int x, int y, int width, int height, int border) {
    const bool left = x < border;
    const bool right = x >= width - border;
    const bool top = y < border;
    const bool bottom = y >= height - border;

    if (top && left) return Zone::TopLeft;
    if (top && right) return Zone::TopRight;
    if (bottom && left) return Zone::BottomLeft;
    if (bottom && right) return Zone::BottomRight;
    if (left) return Zone::Left;
    if (right) return Zone::Right;
    if (top) return Zone::Top;
    if (bottom) return Zone::Bottom;
    return Zone::Move;
}

Rect keep_aspect(Rect r, Zone edge, int ratio_w, int ratio_h, int min_width, Size chrome) {
    if (edge == Zone::Move || ratio_w <= 0 || ratio_h <= 0) {
        return r;
    }

    // Window size from the other window size: take the chrome off, apply the ratio to the video
    // area, add the chrome back. Rounded to the nearest pixel.
    const auto height_for = [&](int w) {
        const int video_w = std::max(w - chrome.width, 0);
        return (video_w * ratio_h + ratio_w / 2) / ratio_w + chrome.height;
    };
    const auto width_for = [&](int h) {
        const int video_h = std::max(h - chrome.height, 0);
        return (video_h * ratio_w + ratio_h / 2) / ratio_h + chrome.width;
    };

    // Dragging the top or bottom edge changes the height and the width follows. Any other edge or
    // corner changes the width and the height follows.
    int w = 0;
    int h = 0;
    if (edge == Zone::Top || edge == Zone::Bottom) {
        h = std::max(r.height(), height_for(min_width));
        w = width_for(h);
    } else {
        w = std::max(r.width(), min_width);
        h = height_for(w);
    }

    // Keep the side opposite the dragged one still.
    if (edge == Zone::Left || edge == Zone::TopLeft || edge == Zone::BottomLeft) {
        r.left = r.right - w;
    } else {
        r.right = r.left + w;
    }
    if (edge == Zone::Top || edge == Zone::TopLeft || edge == Zone::TopRight) {
        r.top = r.bottom - h;
    } else {
        r.bottom = r.top + h;
    }
    return r;
}

Rect default_placement(Rect work_area, int width, int height, int margin) {
    width = std::min(width, work_area.width() - 2 * margin);
    height = std::min(height, work_area.height() - 2 * margin);
    const int right = work_area.right - margin;
    const int bottom = work_area.bottom - margin;
    return Rect{right - width, bottom - height, right, bottom};
}

}  // namespace sidequest
