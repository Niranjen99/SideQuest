#include "sidequest/geometry.h"

#include <gtest/gtest.h>

using sidequest::default_placement;
using sidequest::hit_test;
using sidequest::keep_aspect;
using sidequest::Rect;
using sidequest::Zone;

// hit_test on a 480 x 270 window with 8 px resize edges.

TEST(HitTest, InsideMeansMove) {
    EXPECT_EQ(hit_test(240, 135, 480, 270, 8), Zone::Move);
    EXPECT_EQ(hit_test(8, 8, 480, 270, 8), Zone::Move);  // first pixel past the border
}

TEST(HitTest, Edges) {
    EXPECT_EQ(hit_test(0, 135, 480, 270, 8), Zone::Left);
    EXPECT_EQ(hit_test(479, 135, 480, 270, 8), Zone::Right);
    EXPECT_EQ(hit_test(240, 0, 480, 270, 8), Zone::Top);
    EXPECT_EQ(hit_test(240, 269, 480, 270, 8), Zone::Bottom);
}

TEST(HitTest, CornersWinOverEdges) {
    EXPECT_EQ(hit_test(2, 2, 480, 270, 8), Zone::TopLeft);
    EXPECT_EQ(hit_test(477, 2, 480, 270, 8), Zone::TopRight);
    EXPECT_EQ(hit_test(2, 267, 480, 270, 8), Zone::BottomLeft);
    EXPECT_EQ(hit_test(477, 267, 480, 270, 8), Zone::BottomRight);
}

TEST(HitTest, BorderEndsExactlyAtItsThickness) {
    EXPECT_EQ(hit_test(7, 135, 480, 270, 8), Zone::Left);
    EXPECT_EQ(hit_test(8, 135, 480, 270, 8), Zone::Move);
    EXPECT_EQ(hit_test(471, 135, 480, 270, 8), Zone::Move);
    EXPECT_EQ(hit_test(472, 135, 480, 270, 8), Zone::Right);
}

// keep_aspect at 16:9 with a 240 px minimum width.

TEST(KeepAspect, RightEdgeSetsWidthHeightFollows) {
    const Rect r = keep_aspect(Rect{100, 100, 740, 300}, Zone::Right, 16, 9, 240);
    EXPECT_EQ(r, (Rect{100, 100, 740, 460}));  // 640 wide -> 360 high, top-left stays
}

TEST(KeepAspect, LeftEdgeKeepsRightSideStill) {
    const Rect r = keep_aspect(Rect{100, 100, 740, 300}, Zone::Left, 16, 9, 240);
    EXPECT_EQ(r, (Rect{100, 100, 740, 460}));
    const Rect wider = keep_aspect(Rect{0, 100, 740, 300}, Zone::Left, 16, 9, 240);
    EXPECT_EQ(wider.right, 740);
    EXPECT_EQ(wider.width(), 740);
}

TEST(KeepAspect, BottomEdgeSetsHeightWidthFollows) {
    const Rect r = keep_aspect(Rect{100, 100, 300, 460}, Zone::Bottom, 16, 9, 240);
    EXPECT_EQ(r, (Rect{100, 100, 740, 460}));  // 360 high -> 640 wide
}

TEST(KeepAspect, TopEdgeKeepsBottomStill) {
    const Rect r = keep_aspect(Rect{100, 100, 300, 460}, Zone::Top, 16, 9, 240);
    EXPECT_EQ(r.bottom, 460);
    EXPECT_EQ(r.height(), 360);
    EXPECT_EQ(r.width(), 640);
}

TEST(KeepAspect, TopLeftCornerKeepsBottomRightStill) {
    const Rect r = keep_aspect(Rect{0, 0, 640, 500}, Zone::TopLeft, 16, 9, 240);
    EXPECT_EQ(r, (Rect{0, 140, 640, 500}));
}

TEST(KeepAspect, BottomRightCornerKeepsTopLeftStill) {
    const Rect r = keep_aspect(Rect{10, 20, 650, 100}, Zone::BottomRight, 16, 9, 240);
    EXPECT_EQ(r, (Rect{10, 20, 650, 380}));
}

TEST(KeepAspect, NeverSmallerThanMinimum) {
    const Rect narrow = keep_aspect(Rect{500, 0, 600, 50}, Zone::Left, 16, 9, 240);
    EXPECT_EQ(narrow, (Rect{360, 0, 600, 135}));
    const Rect flat = keep_aspect(Rect{0, 0, 600, 10}, Zone::Bottom, 16, 9, 240);
    EXPECT_EQ(flat, (Rect{0, 0, 240, 135}));
}

TEST(KeepAspect, RoundsToNearestPixel) {
    // 481 * 9 / 16 = 270.56 -> 271
    const Rect r = keep_aspect(Rect{0, 0, 481, 1}, Zone::Right, 16, 9, 240);
    EXPECT_EQ(r.height(), 271);
}

TEST(KeepAspect, MoveOrBadRatioLeavesRectAlone) {
    const Rect in{1, 2, 3, 4};
    EXPECT_EQ(keep_aspect(in, Zone::Move, 16, 9, 240), in);
    EXPECT_EQ(keep_aspect(in, Zone::Right, 0, 9, 240), in);
}

// With chrome: 6 px frame left and right (12 wide), 28 px bar + 6 px bottom frame (34 high).

TEST(KeepAspect, ChromeIsLeftOutOfTheRatio) {
    const Rect r = keep_aspect(Rect{0, 0, 652, 1}, Zone::Right, 16, 9, 240, sidequest::Size{12, 34});
    // video 640 wide -> 360 high, plus 34 of chrome
    EXPECT_EQ(r, (Rect{0, 0, 652, 394}));
}

TEST(KeepAspect, ChromeWhenHeightLeads) {
    const Rect r = keep_aspect(Rect{0, 0, 1, 394}, Zone::Bottom, 16, 9, 240, sidequest::Size{12, 34});
    EXPECT_EQ(r, (Rect{0, 0, 652, 394}));
}

TEST(KeepAspect, ChromeWithMinimumWidth) {
    const Rect r = keep_aspect(Rect{0, 0, 100, 100}, Zone::BottomRight, 16, 9, 252, sidequest::Size{12, 34});
    EXPECT_EQ(r, (Rect{0, 0, 252, 169}));  // video 240 x 135
}

// default_placement: 1920 x 1040 work area (1080p minus a 40 px taskbar).

TEST(DefaultPlacement, BottomRightCornerWithMargin) {
    const Rect r = default_placement(Rect{0, 0, 1920, 1040}, 480, 270, 24);
    EXPECT_EQ(r, (Rect{1416, 746, 1896, 1016}));
}

TEST(DefaultPlacement, FollowsWorkAreaOffset) {
    // A second monitor to the left of the main one, or a taskbar at the top.
    const Rect r = default_placement(Rect{-1920, 40, 0, 1080}, 480, 270, 24);
    EXPECT_EQ(r, (Rect{-504, 786, -24, 1056}));
}

TEST(DefaultPlacement, ShrinksToFitSmallWorkArea) {
    const Rect r = default_placement(Rect{0, 0, 400, 300}, 480, 270, 24);
    EXPECT_EQ(r, (Rect{24, 24, 376, 276}));
}
