// Frame times for --perf, and comparing two dumps pixel by pixel.
#include "ImageDiff.hpp"
#include "RenderStats.hpp"

#include <gtest/gtest.h>

TEST(FrameTimesTest, PercentileOfKnownSeries) {
    FrameTimes times;
    EXPECT_EQ(times.Percentile(50), 0.0f);   // none yet
    for (int ms = 1; ms <= 20; ++ms) times.Add(static_cast<float>(21 - ms));   // 20, 19, ... 1
    EXPECT_EQ(times.Total(), 20u);
    EXPECT_FLOAT_EQ(times.Mean(), 10.5f);
    EXPECT_FLOAT_EQ(times.Percentile(50), 10.0f);    // nearest rank: the 10th of 20
    EXPECT_FLOAT_EQ(times.Percentile(95), 19.0f);    // the 19th
    EXPECT_FLOAT_EQ(times.Percentile(100), 20.0f);
    EXPECT_FLOAT_EQ(times.Percentile(0), 1.0f);
    EXPECT_EQ(times.Line(), "PERF frames=20 mean=10.50 p50=10.00 p95=19.00 max=20.00 ms");
}

TEST(FrameTimesTest, WrapsAtCapacity) {
    FrameTimes times(4);
    for (float ms : {100.0f, 100.0f, 1.0f, 2.0f, 3.0f, 4.0f}) times.Add(ms);
    EXPECT_EQ(times.Total(), 6u);   // the mean is of all of them
    EXPECT_EQ(times.Kept(), 4u);    // the percentiles of the last four
    EXPECT_FLOAT_EQ(times.Mean(), 35.0f);
    EXPECT_FLOAT_EQ(times.Percentile(100), 4.0f);
    EXPECT_FLOAT_EQ(times.Percentile(25), 1.0f);
    EXPECT_FLOAT_EQ(times.KeptMean(), 2.5f);   // the developer overlay's: the last four
    EXPECT_EQ(times.InOrder(), (std::vector<float>{1.0f, 2.0f, 3.0f, 4.0f}));
}

TEST(ImageDiffTest, IdenticalIsZero) {
    const Rgba a = Rgba::Blank(3, 2, 0xFF102030);
    const ImageDiffResult d = ImageDiff::Compare(a, a);
    EXPECT_EQ(d.error, "");
    EXPECT_EQ(d.differing, 0);
    EXPECT_EQ(d.maxDelta, 0);
    EXPECT_EQ(d.x0, -1);
}

TEST(ImageDiffTest, OnePixelBoundingBox) {
    const Rgba a = Rgba::Blank(5, 4, 0xFF102030);
    Rgba b = a;
    b.px[2 * 5 + 3] = 0xFF10203A;   // (3, 2): blue 0x30 -> 0x3A
    b.px[1 * 5 + 1] = 0xFF0F2030;   // (1, 1): red 0x10 -> 0x0F
    const ImageDiffResult d = ImageDiff::Compare(a, b);
    EXPECT_EQ(d.differing, 2);
    EXPECT_EQ(d.maxDelta, 10);
    EXPECT_EQ(std::vector<int>({d.x0, d.y0, d.x1, d.y1}), std::vector<int>({1, 1, 3, 2}));
}

TEST(ImageDiffTest, SizeMismatchIsAnError) {
    const ImageDiffResult d = ImageDiff::Compare(Rgba::Blank(2, 2), Rgba::Blank(2, 3));
    EXPECT_EQ(d.error, "the sizes differ: 2x2 and 2x3");
    EXPECT_EQ(d.differing, 0);
}
