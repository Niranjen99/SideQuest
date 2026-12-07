#pragma once

// Pure window geometry: no Windows headers here, so these rules can be unit-tested on their own.

namespace sidequest {

struct Rect {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;

    int width() const { return right - left; }
    int height() const { return bottom - top; }
    bool operator==(const Rect&) const = default;
};

struct Size {
    int width = 0;
    int height = 0;
};

// Which part of the overlay the mouse is over: an edge or corner (drag to resize) or the inside
// (drag to move).
enum class Zone { Move, Left, Right, Top, Bottom, TopLeft, TopRight, BottomLeft, BottomRight };

// x and y are relative to the window's top-left corner. border is how thick the resize edges are.
Zone hit_test(int x, int y, int width, int height, int border);

// Corrects a rectangle the user is resizing so the video inside keeps the aspect ratio
// ratio_w:ratio_h (16:9) and the window is at least min_width wide. chrome is the space around the
// video (frame on both sides, drag bar plus bottom frame), which is not part of the ratio. edge is
// the edge or corner being dragged; the opposite side stays where it is, so the window doesn't jump.
Rect keep_aspect(Rect proposed, Zone edge, int ratio_w, int ratio_h, int min_width, Size chrome = {});

// Where the overlay first appears: the bottom-right corner of the work area (the screen minus the
// taskbar), margin pixels in from the edges. The size shrinks if the work area is too small.
Rect default_placement(Rect work_area, int width, int height, int margin);

}  // namespace sidequest
