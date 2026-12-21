#include "TextWrap.hpp"
#include <gtest/gtest.h>

namespace {
std::string Wrap(const std::string& text, float width) {   // every character is 1 wide
    return WrapText(text, width, [](const std::string& s) { return static_cast<float>(s.size()); });
}
}  // namespace

TEST(TextWrapTest, BreaksBetweenWords) {
    EXPECT_EQ(Wrap("", 10), "");
    EXPECT_EQ(Wrap("one two", 7), "one two");
    EXPECT_EQ(Wrap("one two", 6), "one\ntwo");
    EXPECT_EQ(Wrap("one two three four", 9), "one two\nthree\nfour");
}

TEST(TextWrapTest, KeepsBreaksAndLongWords) {
    EXPECT_EQ(Wrap("a\nb c", 10), "a\nb c");
    EXPECT_EQ(Wrap("a\n\nb", 10), "a\n\nb");
    EXPECT_EQ(Wrap("an unbelievable thing", 6), "an\nunbelievable\nthing");
}
