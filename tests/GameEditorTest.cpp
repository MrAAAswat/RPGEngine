// game.json changed by the map editor: where a new game starts, its title and
// menu; and the editor's model on a game that has one.
#include "GameEditor.hpp"
#include "FriendlyErrors.hpp"
#include "MapFixture.hpp"
#include "MapViewerModel.hpp"

#include <chrono>

namespace fs = std::filesystem;
using Texts = std::vector<std::string>;

namespace {

// Written by hand: odd spacing, Windows line ends, a field nobody reads.
const std::string FILE_TEXT =
    "{\r\n  \"title\":   \"Two Rooms\",\r\n\r\n  \"saves\": \"two-rooms-1a2b\", \"note\": [1,2 , 3],\r\n"
    "  \"start\": { \"map\": \"R\",  \"y\": 0, \"x\": 0 }\r\n}\r\n";

std::string Replaced(std::string text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from);
    EXPECT_NE(at, std::string::npos) << from;
    return text.replace(at, from.size(), to);
}

}  // namespace

TEST(GameEditorTest, OnlyTheStartChanges) {
    const auto moved = GameEditor::WithStart(FILE_TEXT, {"Garden", 4, 0});
    EXPECT_EQ(moved.error, "");
    EXPECT_EQ(moved.text, Replaced(FILE_TEXT, "\"map\": \"R\",  \"y\": 0, \"x\": 0", "\"map\": \"Garden\",  \"y\": 0, \"x\": 4"));
    EXPECT_EQ(GameEditor::WithStart(FILE_TEXT, {"R", 0, 0}).text, FILE_TEXT);
}

TEST(GameEditorTest, AStartThatIsMissingOrNotAnObjectIsWritten) {
    for (const std::string text : {"{ \"title\": \"T\" }", "{ \"title\": \"T\", \"start\": 5 }", "{ \"title\": \"T\", \"start\": {} }"}) {
        const auto result = GameEditor::WithStart(text, {"R", 1, 2});
        ASSERT_EQ(result.error, "") << text;
        const auto file = nlohmann::json::parse(result.text);
        EXPECT_EQ(file, nlohmann::json::parse(R"({"title": "T", "start": {"map": "R", "x": 1, "y": 2}})")) << text;
    }
}

TEST(GameEditorTest, OnlyTheTitleChanges) {
    const auto named = GameEditor::WithTitle(FILE_TEXT, "  Café \"中文\" ");
    EXPECT_EQ(named.error, "");
    EXPECT_EQ(named.text, Replaced(FILE_TEXT, "\"Two Rooms\"", "\"Café \\\"中文\\\"\""));
    EXPECT_EQ(GameEditor::WithTitle(FILE_TEXT, "Two Rooms").text, FILE_TEXT);
    for (const char* empty : {"", "   ", "\t"}) EXPECT_EQ(GameEditor::WithTitle(FILE_TEXT, empty).error, "the game needs a title");
}

TEST(GameEditorTest, TheMenuIsWrittenOnlyWhereItSaysSomethingElse) {
    EXPECT_EQ(GameEditor::WithMenu(FILE_TEXT, true, true).text, FILE_TEXT);   // both are left out, and that is what it means
    const std::string noMoney = GameEditor::WithMenu(FILE_TEXT, true, false).text;
    EXPECT_FALSE(nlohmann::json::parse(noMoney).contains("bag"));
    EXPECT_EQ(nlohmann::json::parse(noMoney)["money"], false);
    EXPECT_EQ(noMoney.rfind(FILE_TEXT.substr(0, FILE_TEXT.size() - 5), 0), 0u) << noMoney;   // all before it as it was
    EXPECT_EQ(nlohmann::json::parse(GameEditor::WithMenu(noMoney, true, true).text)["money"], true);
    // A wrong value is mended even where it counts as true.
    EXPECT_EQ(GameEditor::WithMenu("{\"bag\": \"yes\"}", true, true).text, "{\"bag\": true}");
}

TEST(GameEditorTest, AFileThatIsNotWholeIsRefused) {
    for (const std::string text : {"", "{ \"title\": ", "[]"}) {
        for (const auto& result : {GameEditor::WithStart(text, {"R", 0, 0}), GameEditor::WithTitle(text, "T"), GameEditor::WithMenu(text, false, false)}) {
            EXPECT_NE(result.error.find("mend it first"), std::string::npos) << text;
            EXPECT_EQ(result.text, text);
        }
    }
}

TEST(GameEditorTest, WhichMapTheEditorOpens) {
    EXPECT_EQ(GameEditor::MapToOpen({"Kitchen", 2, 3}, {"Garden", "Kitchen"}), "Kitchen");
    EXPECT_EQ(GameEditor::MapToOpen({"Kitchn", 2, 3}, {"GENERATED_CAVE", "Garden", "Kitchen"}), "Garden");
    EXPECT_EQ(GameEditor::MapToOpen({}, {"Garden"}), "Garden");
    EXPECT_EQ(GameEditor::MapToOpen({"Kitchen", 2, 3}, {}), "");
}

// ---- The editor's model ----

namespace {

class GameInEditorTest : public ::testing::Test {
protected:
    void SetUp() override {
        f.WritePngs();
        f.Map("R", "0,0,0,0\n0,0,0,0\n", "-1,999,-1,990\n-1,-1,-1,-1\n");
        f.Map("S", "0,0\n", "-1,-1\n");
        f.Connections("R 2 0 -> X 1 1\n");
        f.Data("game.json", FILE_TEXT);
    }
    MapViewerModel Model(const std::string& map = "R") {
        MapViewerModel m(f.Root(), f.Root() + "/mapview");
        m.Open(map);
        return m;
    }
    std::string Game() const {
        std::ifstream in(fs::u8path(f.Root() + "/data/game.json"), std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    }
    // As saved by another program, later than anything before.
    void Save(const std::string& relative) {
        later += std::chrono::seconds(5);
        fs::last_write_time(fs::u8path(f.Root() + "/" + relative), fs::file_time_type::clock::now() + later);
    }
    void SaveGame(const std::string& text) {
        f.Data("game.json", text);
        Save("data/game.json");
    }
    // The problems of game.json.
    static Texts Problems(const MapViewerModel& m) {
        Texts out;
        for (const auto& d : m.Problems())
            if (fs::u8path(d.file).filename() == "game.json") out.push_back(std::to_string(d.line) + ": " + d.text);
        return out;
    }
    Fixture f;
    std::chrono::seconds later{0};
};

}  // namespace

TEST_F(GameInEditorTest, TheGameStartsHereIsOneStepInTheMapsHistory) {
    MapViewerModel m = Model();
    EXPECT_NE(m.HoverText(0, 0).find("\na new game starts here"), std::string::npos) << m.HoverText(0, 0);
    ASSERT_TRUE(m.Do({{{3, 1, 7}}, "a box"}));
    ASSERT_TRUE(m.SetStart(2, 1)) << m.statusLine;
    EXPECT_EQ(Game(), Replaced(FILE_TEXT, "\"y\": 0, \"x\": 0", "\"y\": 1, \"x\": 2"));
    EXPECT_EQ(m.StartHere(), (glm::ivec2(2, 1)));
    EXPECT_EQ(m.HoverText(0, 0).find("a new game starts here"), std::string::npos);
    EXPECT_NE(m.HoverText(2, 1).find("\na new game starts here"), std::string::npos);
    ASSERT_EQ(m.History().size(), 2u);
    EXPECT_EQ(m.History()[1].what, "a new game starts at R 2,1");

    ASSERT_TRUE(m.Undo());
    EXPECT_EQ(Game(), FILE_TEXT);
    EXPECT_EQ(m.StartHere(), (glm::ivec2(0, 0)));
    ASSERT_TRUE(m.Undo());   // the box
    EXPECT_FALSE(m.CanUndo());
    ASSERT_TRUE(m.Redo());
    ASSERT_TRUE(m.Redo());
    EXPECT_EQ(m.StartHere(), (glm::ivec2(2, 1)));
    // There already: nothing is written and there is no step.
    m.SetStart(2, 1);
    EXPECT_EQ(m.History().size(), 2u);
}

TEST_F(GameInEditorTest, AStartOnAnotherMapMovesToThisOne) {
    MapViewerModel m = Model("S");
    EXPECT_EQ(m.StartHere(), (glm::ivec2(-1, -1)));
    EXPECT_EQ(m.HoverText(0, 0).find("a new game starts here"), std::string::npos);
    ASSERT_TRUE(m.SetStart(1, 0)) << m.statusLine;
    EXPECT_EQ(m.Game().start.map, "S");
    EXPECT_EQ(m.StartHere(), (glm::ivec2(1, 0)));
}

TEST_F(GameInEditorTest, AStartNobodyCanStandOnIsRefusedWithTheReason) {
    MapViewerModel m = Model();
    const std::pair<glm::ivec2, const char*> cells[] = {
        {{1, 0}, "can't stand on R 1,0"}, {{3, 0}, "can't stand on R 3,0"}, {{2, 0}, "is a door to X"}, {{4, 0}, "outside the map"}};
    for (const auto& [cell, why] : cells) {
        EXPECT_NE(m.WhyNotStart(cell.x, cell.y).find(why), std::string::npos) << m.WhyNotStart(cell.x, cell.y);
        EXPECT_EQ(m.StartHint(cell.x, cell.y), m.WhyNotStart(cell.x, cell.y));
        EXPECT_FALSE(m.SetStart(cell.x, cell.y));
        EXPECT_NE(m.statusLine.find(why), std::string::npos) << m.statusLine;
    }
    EXPECT_EQ(Game(), FILE_TEXT);
    EXPECT_FALSE(m.CanUndo());
    EXPECT_NE(m.StartHint(2, 1).find("Every new game will start"), std::string::npos);
    EXPECT_NE(m.StartHint(0, 0).find("starts on this cell"), std::string::npos);
}

TEST_F(GameInEditorTest, ABuildsCopyIsNotChanged) {
    std::ofstream(fs::u8path(f.Root() + "/.copied-by-build")) << "x";
    MapViewerModel m = Model();
    EXPECT_FALSE(m.SetStart(2, 1));
    GameEditor::Change to;
    to.title = "Other";
    EXPECT_FALSE(m.SetGame(to));
    EXPECT_EQ(Game(), FILE_TEXT);
}

TEST_F(GameInEditorTest, TitleAndMenuAreOneStep) {
    MapViewerModel m = Model();
    EXPECT_EQ(m.WindowTitle(), "Studio: Two Rooms - R");
    GameEditor::Change to;
    to.title = "The Old Library";
    to.money = false;
    ASSERT_TRUE(m.SetGame(to)) << m.statusLine;
    EXPECT_EQ(m.WindowTitle(), "Studio: The Old Library - R");
    const auto file = nlohmann::json::parse(Game());
    EXPECT_EQ(file["title"], "The Old Library");
    EXPECT_EQ(file["money"], false);
    EXPECT_FALSE(file.contains("bag"));
    EXPECT_EQ(file["saves"], "two-rooms-1a2b");
    EXPECT_EQ(file["start"]["map"], "R");
    ASSERT_EQ(m.History().size(), 1u);
    ASSERT_TRUE(m.Undo());
    EXPECT_EQ(Game(), FILE_TEXT);
    EXPECT_EQ(m.WindowTitle(), "Studio: Two Rooms - R");
    // Only what is asked for is written, whatever the file says by now; and what it said wrongly is mended.
    SaveGame(Replaced(FILE_TEXT, "\"note\"", "\"bag\": 5, \"note\""));
    GameEditor::Change money;
    money.money = false;
    SaveGame(Replaced(Replaced(FILE_TEXT, "Two Rooms", "Three Rooms"), "\"note\"", "\"bag\": 5, \"note\""));
    ASSERT_TRUE(m.SetGame(money)) << m.statusLine;
    EXPECT_EQ(m.Game().title, "Three Rooms");
    EXPECT_EQ(nlohmann::json::parse(Game())["bag"], true);
    EXPECT_FALSE(m.Game().money);
    EXPECT_NE(m.statusLine.find("shows no money"), std::string::npos) << m.statusLine;
    SaveGame(FILE_TEXT);
    ASSERT_TRUE(m.SetGame({}));
    to.title = " ";
    EXPECT_FALSE(m.SetGame(to));
    EXPECT_EQ(Game(), FILE_TEXT);
}

TEST_F(GameInEditorTest, ProblemsFollowTheStart) {
    f.Map("R", "0,0,0,0\n0,0,0,0\n", "-1,999,300,999\n-1,999,999,-1\n");   // the card is walled in
    f.Connections("");
    MapViewerModel m = Model();
    auto cutOff = [&] {
        for (const auto& d : m.Problems())
            if (d.text.rfind("item 300", 0) == 0) return true;
        return false;
    };
    EXPECT_TRUE(cutOff());
    ASSERT_TRUE(m.SetStart(3, 1)) << m.statusLine;
    EXPECT_TRUE(cutOff());
    ASSERT_TRUE(m.Do({{{2, 1, -1}}, "took a wall away"}));
    EXPECT_FALSE(cutOff());
    ASSERT_TRUE(m.Undo());
    ASSERT_TRUE(m.Undo());
    ASSERT_TRUE(m.Do({{{2, 1, -1}}, "took a wall away"}));   // now only from the other side
    EXPECT_TRUE(cutOff());
    SaveGame(Replaced(FILE_TEXT, "\"y\": 0, \"x\": 0", "\"y\": 1, \"x\": 3"));   // and from outside
    ASSERT_TRUE(m.Poll());
    EXPECT_FALSE(cutOff());
}

TEST_F(GameInEditorTest, AStartThatCantBeIsAProblemOnEveryMap) {
    SaveGame(Replaced(FILE_TEXT, "\"R\"", "\"Rr\""));
    for (const char* map : {"R", "S"}) {
        MapViewerModel m = Model(map);
        EXPECT_EQ(Problems(m), Texts{"5: a new game can't start: there is no map \"Rr\"; did you mean \"R\"?"}) << map;
        EXPECT_EQ(m.WhyNotEditable(), "");
        ASSERT_TRUE(m.SetStart(0, 0)) << m.statusLine;   // mended there
        EXPECT_EQ(Problems(m), Texts{});
        ASSERT_TRUE(m.Undo());
        EXPECT_EQ(Problems(m).size(), 1u);
    }
}

TEST_F(GameInEditorTest, AWallOnTheStartIsMarkedOnItsCell) {
    MapViewerModel m = Model();
    EXPECT_EQ(Problems(m), Texts{});
    ASSERT_TRUE(m.Do({{{0, 0, 999}}, "a wall"}));
    ASSERT_EQ(Problems(m).size(), 1u);
    EXPECT_NE(m.HoverText(0, 0).find("nobody can stand at R"), std::string::npos) << m.HoverText(0, 0);
    // The start's map changed outside, seen from another one.
    MapViewerModel other = Model("S");
    EXPECT_EQ(Problems(other).size(), 1u);
    f.Map("R", "0,0,0,0\n0,0,0,0\n", "-1,999,-1,990\n-1,-1,-1,-1\n");
    Save("maps/R_props.csv");
    ASSERT_TRUE(other.Poll());
    EXPECT_EQ(Problems(other), Texts{});
    // And renamed outside.
    for (const char* layer : {"_ground.csv", "_props.csv"})
        fs::rename(fs::u8path(f.Root() + "/maps/R" + layer), fs::u8path(f.Root() + "/maps/Hall" + layer));
    ASSERT_TRUE(other.Poll());
    ASSERT_EQ(Problems(other).size(), 1u);
    EXPECT_NE(Problems(other)[0].find("there is no map \"R\""), std::string::npos);
}

TEST_F(GameInEditorTest, AHalfTypedFileLeavesTheEditorUsable) {
    MapViewerModel m = Model();
    const std::string half = FILE_TEXT.substr(0, 40);
    SaveGame(half);
    ASSERT_TRUE(m.Poll());
    ASSERT_EQ(Problems(m).size(), 1u);
    EXPECT_NE(Problems(m)[0].find("not valid JSON"), std::string::npos) << Problems(m)[0];
    EXPECT_EQ(m.WhyNotEditable(), "");
    ASSERT_TRUE(m.Do({{{3, 1, 7}}, "a box"}));   // maps are edited as before
    EXPECT_FALSE(m.SetStart(2, 1));
    EXPECT_NE(m.statusLine.find("mend it first"), std::string::npos) << m.statusLine;
    EXPECT_NE(m.WhyNotGame().find("mend it first"), std::string::npos);
    GameEditor::Change to;
    to.title = "Other";
    EXPECT_FALSE(m.SetGame(to));
    EXPECT_EQ(Game(), half);
    EXPECT_EQ(m.StartHere(), (glm::ivec2(0, 0)));   // where it was, till the file can be read
    fs::remove(fs::u8path(f.Root() + "/data/game.json"));
    ASSERT_TRUE(m.Poll());
    EXPECT_EQ(Problems(m), Texts{"1: missing"});
    EXPECT_FALSE(m.SetStart(2, 1));
    EXPECT_FALSE(fs::exists(fs::u8path(f.Root() + "/data/game.json")));
    SaveGame(FILE_TEXT);
    ASSERT_TRUE(m.Poll());
    EXPECT_EQ(Problems(m), Texts{});
    EXPECT_TRUE(m.SetStart(2, 1)) << m.statusLine;
}

TEST_F(GameInEditorTest, AWrongFieldIsNamedAtItsLine) {
    SaveGame(Replaced(Replaced(FILE_TEXT, "\"two-rooms-1a2b\"", "\"Two Rooms\""), "\"x\": 0", "\"x\": \"0\""));
    MapViewerModel m = Model();
    const Texts problems = Problems(m);
    ASSERT_EQ(problems.size(), 2u);
    EXPECT_EQ(problems[0].rfind("4: saves: ", 0), 0u) << problems[0];
    EXPECT_EQ(problems[1].rfind("5: start.x: ", 0), 0u) << problems[1];
    EXPECT_TRUE(m.SetStart(2, 1)) << m.statusLine;   // mends it
    EXPECT_EQ(Problems(m).size(), 1u);
}

// Growing at the left or the top would give the start another number.
TEST_F(GameInEditorTest, TheStartNamesACell) {
    f.Connections("");
    MapViewerModel m = Model();
    EXPECT_NE(m.NamedBy().find("the start of a new game"), std::string::npos) << m.NamedBy();
    EXPECT_EQ(Model("S").NamedBy(), "");
}

TEST_F(GameInEditorTest, AGameWithCodeHasNoneOfIt) {
    fs::remove(fs::u8path(f.Root() + "/data/game.json"));
    f.Map(MakeGame()->Start().map, "0,0,0\n", "-1,-1,-1\n");
    MapViewerModel m = Model(MakeGame()->Start().map);
    EXPECT_FALSE(m.HasGame());
    EXPECT_EQ(m.WindowTitle(), "Studio: " + MakeGame()->Start().map);
    EXPECT_EQ(m.StartHere(), (glm::ivec2(-1, -1)));
    EXPECT_FALSE(m.SetStart(0, 0));
    EXPECT_FALSE(m.SetGame({}));
    EXPECT_EQ(Problems(m), Texts{});
    EXPECT_FALSE(fs::exists(fs::u8path(f.Root() + "/data/game.json")));
}

// Neither a file's name nor a field's, wherever the reason is shown.
TEST_F(GameInEditorTest, SimpleModeNamesNoFile) {
    auto wordy = [](const std::string& text) {
        return text.empty() || text.find(".json") != std::string::npos || text.find(".txt") != std::string::npos ||
               text.find('"') != std::string::npos || text.find("RPGENGINE") != std::string::npos;
    };
    MapViewerModel m = Model();
    m.simple = true;
    EXPECT_NE(m.NamedBy().find("the start of a new game"), std::string::npos) << m.NamedBy();   // why it can't grow there
    EXPECT_FALSE(wordy(m.NamedBy())) << m.NamedBy();
    SaveGame(Replaced(FILE_TEXT, "two-rooms-1a2b", "Two Rooms"));
    ASSERT_TRUE(m.Poll());
    ASSERT_EQ(Problems(m).size(), 1u);
    EXPECT_FALSE(wordy(m.Plain(m.Problems()[0]))) << m.Plain(m.Problems()[0]);
    SaveGame("{");
    ASSERT_TRUE(m.Poll());
    EXPECT_FALSE(wordy(m.WhyNotGame())) << m.WhyNotGame();
    EXPECT_FALSE(wordy(m.WhyNotStart(2, 1))) << m.WhyNotStart(2, 1);
    EXPECT_FALSE(wordy(m.Plain(m.Problems()[0]))) << m.Plain(m.Problems()[0]);
    EXPECT_FALSE(m.SetStart(2, 1));
    EXPECT_FALSE(wordy(m.statusLine)) << m.statusLine;
    std::ofstream(fs::u8path(f.Root() + "/.copied-by-build")) << "x";
    MapViewerModel copy = Model();
    copy.simple = true;
    EXPECT_FALSE(wordy(copy.WhyNotGame())) << copy.WhyNotGame();
}

// Half a start is none: 0 for what is wrong would mark a cell nobody chose.
TEST_F(GameInEditorTest, AStartThatIsWrittenWrongIsNowhere) {
    for (const std::string& text : {Replaced(FILE_TEXT, "\"x\": 0", "\"x\": \"0\""), Replaced(FILE_TEXT, ", \"x\": 0", ""),
                                   Replaced(FILE_TEXT, "\"y\": 0", "\"y\": null"), Replaced(FILE_TEXT, "\"R\"", "7")}) {
        SaveGame(text);
        MapViewerModel m = Model();
        EXPECT_EQ(m.StartHere(), (glm::ivec2(-1, -1))) << text;
        EXPECT_EQ(m.HoverText(0, 0).find("a new game starts here"), std::string::npos) << text;
        EXPECT_EQ(Problems(m).size(), 1u) << text;
        for (const auto& d : m.Problems()) EXPECT_FALSE(d.error && d.x == 0 && d.y == 0) << d.text;
        EXPECT_TRUE(m.SetStart(0, 0)) << m.statusLine;
        EXPECT_EQ(m.StartHere(), (glm::ivec2(0, 0)));
        EXPECT_EQ(Problems(m), Texts{});
    }
}

TEST_F(GameInEditorTest, SimpleModeSaysWhatIsWrongAndHowToMendIt) {
    const std::string mend = "Right-click a cell and choose \"The game starts here\"";
    MapViewerModel m = Model();
    auto plain = [&](const std::string& text) {
        SaveGame(text);
        m.Poll();
        std::string all;
        for (const auto& d : m.Problems())
            if (fs::u8path(d.file).filename() == "game.json") all += m.Plain(d) + "\n";
        return all;
    };
    EXPECT_EQ(plain(Replaced(FILE_TEXT, "\"R\"", "\"Rr\"")),
              "A new game can't start: there is no map called \"Rr\"; did you mean \"R\"? " + mend + "\n");
    EXPECT_EQ(plain(Replaced(FILE_TEXT, "\"R\"", "\"Hall\"")), "A new game can't start: there is no map called \"Hall\". " + mend + "\n");
    EXPECT_EQ(plain(Replaced(FILE_TEXT, "\"x\": 0", "\"x\": 9")), "A new game can't start: 9,0 is past the edge of R. " + mend + "\n");
    EXPECT_EQ(plain(Replaced(FILE_TEXT, "\"x\": 0", "\"x\": 1")),
              "A new game can't start: nobody can stand at 1,0 on R, the wall is in the way. " + mend + "\n");
    EXPECT_EQ(plain(Replaced(FILE_TEXT, "\"x\": 0", "\"x\": \"0\"")), "The game doesn't say well where a new game starts. " + mend + "\n");
    EXPECT_EQ(plain(Replaced(FILE_TEXT, "\"Two Rooms\"", "\"\"")), "The game has no title. Give it one with Game > Title and menu\n");
    EXPECT_NE(plain("{").find("can't be read"), std::string::npos);
    EXPECT_EQ(plain("{").find("parse"), std::string::npos) << plain("{");
}
