#include "FileNames.hpp"
#include "TestHelpers.hpp"

TEST(FileNamesTest, KeepsWhatAFileNameCanHave) {
    EXPECT_EQ(FileNames::For("The Old Library"), "The Old Library");
    EXPECT_EQ(FileNames::For("圖書館 é"), "圖書館 é");
    EXPECT_EQ(FileNames::For("Mr. Fox"), "Mr. Fox");
    EXPECT_EQ(FileNames::For("A: B?"), "A B");
    EXPECT_EQ(FileNames::For("../up\\and\"over\""), ".. up and over");
    EXPECT_EQ(FileNames::For("  a \n b. . "), "a b");
    for (const char* none : {"", "...", " ", "???"}) EXPECT_EQ(FileNames::For(none), "") << none;
}

TEST(FileNamesTest, NeverADevicesName) {
    EXPECT_EQ(FileNames::For("CON"), "The CON");
    EXPECT_EQ(FileNames::For("nul.txt"), "The nul.txt");
    EXPECT_EQ(FileNames::For("Com1"), "The Com1");
    EXPECT_EQ(FileNames::For("Con Man"), "Con Man");
    EXPECT_EQ(FileNames::For("Command"), "Command");
}

TEST(FileNamesTest, CutsLongTitlesBetweenCharacters) {
    std::string title;
    for (int i = 0; i < 70; ++i) title += "館";
    EXPECT_EQ(FileNames::For(title), title.substr(0, 60 * 3));
}
