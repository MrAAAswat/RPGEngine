#include <gtest/gtest.h>

#include "MapFixture.hpp"
#include "MapViewerModel.hpp"
#include "PngIO.hpp"
#include "SpriteImport.hpp"

#include <algorithm>
#include <filesystem>
#include <set>

namespace fs = std::filesystem;
using SpriteImport::Dir;
using SpriteImport::Pick;

namespace {

// Every picture is 16 x 24 unless the test says otherwise.
SpriteImport::Picture Usual(const std::string&) { return {{SpriteImport::USUAL_W, SpriteImport::USUAL_H}, ""}; }

std::vector<Pick> FourWays(const std::string& folder = "/in") {
    return {{folder + "/janitor down.png", Dir::DOWN, 1},
            {folder + "/janitor up.png", Dir::UP, 1},
            {folder + "/janitor left.png", Dir::LEFT, 1},
            {folder + "/janitor right.png", Dir::RIGHT, 1}};
}

bool Says(const std::vector<std::string>& lines, const std::string& part) {
    return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.find(part) != std::string::npos; });
}

}  // namespace

TEST(SpriteImportTest, GuessReadsTheWayAndTheStep) {
    auto guess = [](const std::string& file) { return SpriteImport::Guess(file); };
    ASSERT_TRUE(guess("/x/janitor down.png"));
    EXPECT_EQ(guess("/x/janitor down.png")->dir, Dir::DOWN);
    EXPECT_EQ(guess("/x/janitor down.png")->frame, 1);
    EXPECT_EQ(guess("Janitor_Left2.png")->dir, Dir::LEFT);
    EXPECT_EQ(guess("Janitor_Left2.png")->frame, 2);
    EXPECT_EQ(guess("walk-up-3.png")->dir, Dir::UP);
    EXPECT_EQ(guess("walk-up-3.png")->frame, 3);
    EXPECT_EQ(guess("JanitorRight.png")->dir, Dir::RIGHT);
    EXPECT_EQ(guess("guard front.png")->dir, Dir::DOWN);
    EXPECT_EQ(guess("guard back.png")->dir, Dir::UP);
    EXPECT_FALSE(guess("portrait.png"));
    EXPECT_FALSE(guess("down5.png"));   // a person has two steps, not five
}

TEST(SpriteImportTest, NameIsTheWordsTheFilesShare) {
    EXPECT_EQ(SpriteImport::NameFrom({"/a/janitor down.png", "/a/janitor up.png"}), "Janitor");
    EXPECT_EQ(SpriteImport::NameFrom({"old_janitor_left.png", "old_janitor_right2.png"}), "OldJanitor");
    EXPECT_EQ(SpriteImport::NameFrom({"down.png"}), "");
    EXPECT_EQ(SpriteImport::Target("Janitor", Dir::LEFT, 2), "npcs/Janitor_Left2.png");
    EXPECT_EQ(SpriteImport::Target("Janitor", Dir::DOWN, 1), "npcs/Janitor_Down.png");
}

TEST(SpriteImportTest, CaseOnlyClashRefused) {
    // On Windows "Janitor_Down.png" would write over "janitor_Down.png"; on Linux the game
    // would find one or the other by the name a person uses.
    const auto plan = SpriteImport::Make("Janitor", FourWays(), {"Grant_Down.png", "janitor_Up.png"}, Usual);
    EXPECT_FALSE(plan.Ready());
    EXPECT_TRUE(plan.copies.empty());
    ASSERT_EQ(plan.problems.size(), 1u);
    EXPECT_NE(plan.problems[0].find("npcs/janitor_Up.png"), std::string::npos) << plan.problems[0];
    EXPECT_NE(plan.problems[0].find("other letters"), std::string::npos) << plan.problems[0];

    // The same name, in the same letters: there already.
    const auto same = SpriteImport::Make("Janitor", FourWays(), {"Janitor_Down.png"}, Usual);
    ASSERT_FALSE(same.Ready());
    EXPECT_TRUE(Says(same.problems, "already")) << same.problems[0];

    // A look whose name only starts the same is another look.
    EXPECT_TRUE(SpriteImport::Make("Janitor", FourWays(), {"Janitor_Old_Down.png", "Janitors_Down.png"}, Usual).Ready());
}

TEST(SpriteImportTest, MissingDirectionsExplained) {
    // Only facing down, with both steps: every other way shows the down picture.
    const std::vector<Pick> down = {{"/in/a.png", Dir::DOWN, 1}, {"/in/b.png", Dir::DOWN, 2}, {"/in/c.png", Dir::DOWN, 3}};
    const auto plan = SpriteImport::Make("Guard", down, {}, Usual);
    ASSERT_TRUE(plan.Ready()) << plan.problems[0];
    EXPECT_TRUE(Says(plan.notes, "facing up, they look as they do facing down"));
    EXPECT_TRUE(Says(plan.notes, "facing left, they look as they do facing down"));
    EXPECT_TRUE(Says(plan.notes, "facing right, they look as they do facing down"));
    EXPECT_FALSE(Says(plan.notes, "glide"));   // down has its steps

    // Left without right: facing right is left's picture (NPC::LoadSprites); no steps: they glide.
    const auto two = SpriteImport::Make("Guard", {{"/in/d.png", Dir::DOWN, 1}, {"/in/l.png", Dir::LEFT, 1}}, {}, Usual);
    ASSERT_TRUE(two.Ready());
    EXPECT_TRUE(Says(two.notes, "facing right, they look as they do facing left"));
    EXPECT_TRUE(Says(two.notes, "no steps for down, left"));

    // All four: nothing to explain but the missing steps.
    const auto four = SpriteImport::Make("Janitor", FourWays(), {}, Usual);
    ASSERT_TRUE(four.Ready());
    ASSERT_EQ(four.notes.size(), 1u);
    EXPECT_TRUE(Says(four.notes, "no steps for down, up, left, right"));

    // Without a down picture there is no look: the editor and the checks find one by it.
    const auto none = SpriteImport::Make("Guard", {{"/in/u.png", Dir::UP, 1}}, {}, Usual);
    EXPECT_FALSE(none.Ready());
    EXPECT_TRUE(Says(none.problems, "no down picture"));
}

TEST(SpriteImportTest, OtherProblemsAreNamed) {
    // A step without its standing picture, two pictures for one place, a bad name, a picture the game can't draw.
    EXPECT_TRUE(Says(SpriteImport::Make("Guard", {{"/d.png", Dir::DOWN, 1}, {"/l2.png", Dir::LEFT, 2}}, {}, Usual).problems,
                     "l2.png is step 2 of left, but there is no left picture"));
    EXPECT_TRUE(Says(SpriteImport::Make("Guard", {{"/a.png", Dir::DOWN, 1}, {"/b.png", Dir::DOWN, 1}}, {}, Usual).problems,
                     "a.png and b.png are both the down picture"));
    EXPECT_TRUE(Says(SpriteImport::Make("2pac", FourWays(), {}, Usual).problems, "can't be a picture's name"));
    EXPECT_TRUE(Says(SpriteImport::Make("Jan itor", FourWays(), {}, Usual).problems, "can't be a picture's name"));
    EXPECT_TRUE(Says(SpriteImport::Make("", FourWays(), {}, Usual).problems, "give the pictures a name"));
    EXPECT_TRUE(Says(SpriteImport::Make("Guard", {{"/d.jpg", Dir::DOWN, 1}}, {}, Usual).problems, "isn't a PNG"));
    const auto bad = [](const std::string&) { return SpriteImport::Picture{{16, 24}, "the game can't draw it"}; };
    EXPECT_TRUE(Says(SpriteImport::Make("Guard", {{"/d.png", Dir::DOWN, 1}}, {}, bad).problems, "d.png: the game can't draw it"));

    // Sizes: other than most people's, or not all alike.
    const auto big = [](const std::string&) { return SpriteImport::Picture{{32, 32}, ""}; };
    EXPECT_TRUE(Says(SpriteImport::Make("Guard", {{"/d.png", Dir::DOWN, 1}}, {}, big).notes, "most people here are 16x24"));
    const auto mixed = [](const std::string& f) {
        return SpriteImport::Picture{f == "/l.png" ? glm::ivec2(16, 20) : glm::ivec2(16, 24), ""};
    };
    EXPECT_TRUE(Says(SpriteImport::Make("Guard", {{"/d.png", Dir::DOWN, 1}, {"/l.png", Dir::LEFT, 1}}, {}, mixed).notes,
                     "aren't all the same size"));
}

TEST(SpriteImportTest, NamesAreExactCase) {
    // Four pictures named as a person might name them, imported into a game folder through the
    // editor: they become npcs/Janitor_<Dir>.png, letter for letter, in one undo step.
    Fixture f;
    f.WritePngs();
    f.Map("E", "0,0,0\n0,0,0\n", "-1,7,-1\n103,300,-1\n");
    const fs::path drops = fs::u8path(f.Root()) / "drops";
    fs::create_directories(drops);
    std::vector<Pick> picks;
    for (const char* way : {"down", "up", "left", "right"}) {
        const std::string file = (drops / (std::string("janitor ") + way + ".png")).generic_u8string();
        std::string error;
        ASSERT_TRUE(PngIO::SavePng(Rgba::Blank(16, 24, 0xFF3060A0), file, error)) << error;
        const auto guess = SpriteImport::Guess(file);
        ASSERT_TRUE(guess) << file;
        picks.push_back(*guess);
    }
    MapViewerModel m(f.Root(), (fs::u8path(f.Root()) / "mapview").generic_u8string());
    m.Open("E");
    const std::string name = SpriteImport::NameFrom({picks[0].file, picks[1].file});
    ASSERT_EQ(name, "Janitor");
    const auto plan = SpriteImport::Make(name, picks, m.SpriteFiles(), [&m](const std::string& file) { return m.PictureOf(file); });
    ASSERT_TRUE(plan.Ready()) << plan.problems[0];
    ASSERT_TRUE(m.ImportSprites(plan, name)) << m.statusLine;

    std::set<std::string> there;
    for (const auto& file : fs::directory_iterator(fs::u8path(f.Root()) / "npcs"))   // (the fixture's own are there too)
        if (file.path().filename().u8string().rfind("Janitor", 0) == 0) there.insert(file.path().filename().u8string());
    EXPECT_EQ(there, (std::set<std::string>{"Janitor_Down.png", "Janitor_Left.png", "Janitor_Right.png", "Janitor_Up.png"}));
    const auto sprites = m.Sprites();
    EXPECT_NE(std::find(sprites.begin(), sprites.end(), "Janitor"), sprites.end());   // a person can wear it now
    EXPECT_EQ(m.PictureOf(f.Root() + "/npcs/Janitor_Left.png").size, glm::ivec2(16, 24));

    // Importing again is refused: they are there.
    EXPECT_FALSE(SpriteImport::Make(name, picks, m.SpriteFiles(), SpriteImport::PngLook).Ready());

    // One undo takes all four away; redo puts them back.
    ASSERT_TRUE(m.Undo()) << m.statusLine;
    EXPECT_FALSE(fs::exists(fs::u8path(f.Root()) / "npcs" / "Janitor_Down.png"));
    EXPECT_FALSE(fs::exists(fs::u8path(f.Root()) / "npcs" / "Janitor_Right.png"));
    ASSERT_TRUE(m.Redo()) << m.statusLine;
    EXPECT_TRUE(fs::exists(fs::u8path(f.Root()) / "npcs" / "Janitor_Up.png"));
}

TEST(SpriteImportTest, PngSizeReadsTheHeader) {
    Fixture f;
    const std::string png = f.Root() + "/one.png", text = f.Root() + "/one.txt";
    std::string error;
    ASSERT_TRUE(PngIO::SavePng(Rgba::Blank(16, 24, 0xFFFFFFFF), png, error)) << error;
    std::ofstream(fs::u8path(text)) << "not a picture";
    EXPECT_EQ(SpriteImport::PngSize(png), glm::ivec2(16, 24));
    EXPECT_EQ(SpriteImport::PngSize(text), glm::ivec2(0, 0));
    EXPECT_EQ(SpriteImport::PngSize(f.Root() + "/none.png"), glm::ivec2(0, 0));
}
