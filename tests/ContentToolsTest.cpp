// The content tools (--check, --schema, --story-report, --map-text) on the
// game's real content, without a window.
#include "CommandLine.hpp"
#include "ContentTools.hpp"
#include "FriendlyErrors.hpp"
#include "MapFixture.hpp"
#include "ResourcePaths.hpp"
#include "TestHelpers.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <regex>
#include <set>
#include <sstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

class ContentToolsTest : public GameDataTest {
protected:
    ContentTools::GameRuleSet rules;
};

TEST_F(ContentToolsTest, TheGamesContentHasNoProblems) {
    for (const auto& problem : ContentTools::CheckAll()) ADD_FAILURE() << problem.Text();
}

// A finding is its check's words taken apart, and put together again they are the same.
TEST(FindingTest, NamesTheFileAndTheLineItsWordsBeginWith) {
    using ContentTools::Finding;
    const auto expect = [](const std::string& text, const std::string& file, int line, const std::string& message) {
        const Finding f = ContentTools::MakeFinding(Finding::Severity::WARNING, text);
        EXPECT_EQ(f.severity, Finding::Severity::WARNING);
        EXPECT_EQ(f.file, file) << text;
        EXPECT_EQ(f.line, line) << text;
        EXPECT_EQ(f.message, message) << text;
        EXPECT_EQ(f.Text(), text);
    };
    expect("npcs.json: NPC 103: then[0]: give_item: unknown item \"Lamb\"", "npcs.json", 0,
           "NPC 103: then[0]: give_item: unknown item \"Lamb\"");
    expect("connections.txt:3: there is no map \"X\"", "connections.txt", 3, "there is no map \"X\"");
    expect("maps/T_props.csv: item 300 on T (map:T#/1/2): flag \"a\"", "maps/T_props.csv", 0, "item 300 on T (map:T#/1/2): flag \"a\"");
    expect("My Room_props.csv:3: a wall", "My Room_props.csv", 3, "a wall");   // a map's name may have a space
    expect("no way to read npcs.json: x", "", 0, "no way to read npcs.json: x");
    expect("the culprit \"boss\" can't be accused", "", 0, "the culprit \"boss\" can't be accused");
    expect("map T: see T_props.csv:3: a wall", "", 0, "map T: see T_props.csv:3: a wall");   // not what it begins with
    expect("zones.json:0: x", "", 0, "zones.json:0: x");                                      // no such line: left as it is
}

TEST_F(ContentToolsTest, WarningsAreReportedButDontFail) {
    Fixture f;   // prop 8 is 16x200
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    EXPECT_EQ(ContentTools::CheckWarnings(catalog, f.images),
              std::vector<std::string>{"props.json: prop 8 (Tower.png): 400 world units from its centre to its edge, "
                                       "more than the 383 the game keeps drawn off-screen; it pops in at the screen edge"});
    // Too tall isn't an error; the only one is the fixture's NPC without a sprite.
    EXPECT_EQ(ContentTools::CheckImages(catalog, f.images),
              std::vector<std::string>{"npcs.json: NPC 105: no sprite for texture \"Foo\" (the game draws Grant)"});
    EXPECT_TRUE(ContentTools::CheckAll().empty());
}

// ---- --check as a person sees it ----

namespace {

// A stream that says when what was written to it is shown.
class Shown : public std::stringbuf {
public:
    std::function<void()> onFlush;

protected:
    int sync() override {
        if (onFlush) onFlush();
        return 0;
    }
};

// ContentTools::CheckCommand on a copy of the game's files.
class CheckCommandTest : public GameDataTest {
protected:
    void SetUp() override {
        GameDataTest::SetUp();
        const std::string real = ResourcePaths::Root();
        dir = fs::temp_directory_path() / ("rpgengine_check_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(dir);
        for (const char* folder : {"data", "maps"}) fs::copy(fs::u8path(real) / folder, dir / folder, fs::copy_options::recursive);
        std::ofstream(dir / "assets-from.txt") << real << "\n";   // the pictures
        m_Real = ResourcePaths::Detail::UseRoot(dir.generic_u8string());
    }
    void TearDown() override {
        ResourcePaths::Detail::UseRoot(m_Real);
        ItemDatabase::Load(ResourcePath("/data/items.json"));   // the copy's was loaded
        std::error_code ec;
        fs::remove_all(dir, ec);
    }

    void Append(const std::string& file, const char* list, const std::string& entry) {
        json data;
        std::ifstream(dir / "data" / file) >> data;
        data[list].push_back(json::parse(entry));
        std::ofstream(dir / "data" / file) << data.dump(1);
    }
    // A trigger whose effect doesn't exist: a problem one of the first checks finds.
    void AddAProblem() { Append("triggers.json", "triggers", R"({"id": "bad", "on": "MapEntered", "then": [{"no_such_effect": "x"}]})"); }

    // NPC 160, whom a test adds, stands on PlayerHouse.
    void Place160() {
        const fs::path props = dir / "maps" / "PlayerHouse_props.csv";
        std::stringstream text;
        text << std::ifstream(props, std::ios::binary).rdbuf();
        std::string map = text.str();
        size_t at = 0;
        for (int row = 0; row < 3; ++row) at = map.find('\n', at) + 1;
        at = map.find(',', at) + 1;
        map.replace(at, map.find(',', at) - at, "160");
        std::ofstream(props, std::ios::binary) << map;
    }
    // Nobody pays for the game's own things: a test says what can be sold.
    void NoSellPrices() {
        json data;
        std::ifstream(dir / "data" / "items.json") >> data;
        for (auto& item : data["items"]) item.erase("sellPrice");
        std::ofstream(dir / "data" / "items.json") << data.dump(1);
    }

    int Check(size_t maxMoves, bool full = false) {
        ParsedArgs args;
        args.tool = "--check";
        if (full) args.flags["--full"] = "";
        std::ostream out(&shown);
        return ContentTools::CheckCommand(args, out, maxMoves);
    }
    std::string LastLine() const {
        std::istringstream in(shown.str());
        std::string line, last;
        while (std::getline(in, line)) last = line;
        return last;
    }

    fs::path dir;
    Shown shown;

private:
    std::string m_Real;
};

}  // namespace

// Whoever waits sees the first finding at once: here they repair, on seeing
// it, a file that a later check reads, and that one finds nothing any more.
TEST_F(CheckCommandTest, AFindingIsShownBeforeTheNextCheckRuns) {
    AddAProblem();
    const fs::path warps = dir / "maps" / "connections.txt", good = dir / "connections.good";
    fs::copy_file(warps, good);
    std::ofstream(warps, std::ios::app) << "\nnonsense\n";
    shown.onFlush = [&] {
        if (shown.str().find("no_such_effect") != std::string::npos) fs::copy_file(good, warps, fs::copy_options::overwrite_existing);
    };
    EXPECT_EQ(Check(StorySearch::CHECK_MOVES), 1);
    EXPECT_NE(shown.str().find("no_such_effect"), std::string::npos) << shown.str();
    EXPECT_EQ(shown.str().find("connections.txt"), std::string::npos) << shown.str();
}

TEST_F(CheckCommandTest, TheStoryIsntPlayedWhileThereAreProblems) {
    AddAProblem();
    EXPECT_EQ(Check(1), 1);
    EXPECT_NE(shown.str().find("the story wasn't played"), std::string::npos) << shown.str();
    EXPECT_EQ(shown.str().find("the story search stopped"), std::string::npos) << shown.str();
    EXPECT_EQ(LastLine().rfind("1 problem(s)", 0), 0u) << LastLine();
}

// Several checks read each file, but what is wrong with the whole of it is said once,
// before what follows from it.
TEST_F(CheckCommandTest, AFileThatCantBeReadIsSaidOnceAndFirst) {
    const auto problems = [&](const std::string& file) {
        std::vector<std::string> all = ContentTools::Texts(ContentTools::CheckAll()), about;
        EXPECT_FALSE(all.empty()) << file;
        if (!all.empty()) {
            EXPECT_NE(all[0].find(file + ": "), std::string::npos) << file << ": " << all[0];
        }
        for (const auto& p : all)
            if (p.find("not valid JSON") != std::string::npos || p.find("json.exception") != std::string::npos ||
                p.find("can't open") != std::string::npos || p.find(".json: missing") != std::string::npos)
                about.push_back(p);
        EXPECT_EQ(about.size(), 1u) << file << ": " << testing::PrintToString(about);
    };
    for (const char* file : {"npcs.json", "items.json", "tiles.json", "clues.json", "dialogues.json", "triggers.json", "zones.json", "display.json"}) {
        const fs::path path = dir / "data" / file, good = dir / "good.json";
        fs::copy_file(path, good, fs::copy_options::overwrite_existing);
        std::ofstream(path) << "{ \"a\": [1, 2 \"b\"] }";
        problems(file);
        fs::copy_file(good, path, fs::copy_options::overwrite_existing);
    }
    fs::remove(dir / "assets-from.txt");   // which would give the real game's file
    ResourcePaths::Detail::UseRoot(dir.generic_u8string());
    fs::remove(dir / "data" / "npcs.json");
    problems("npcs.json");
}

TEST_F(CheckCommandTest, WhatTheStoryLacksComesAfterItsCause) {
    std::ofstream(dir / "maps" / "connections.txt") << "nonsense\n";   // nothing leads anywhere
    const std::vector<std::string> all = ContentTools::Texts(ContentTools::CheckAll());
    const auto first = [&](const std::string& text) {
        return std::find_if(all.begin(), all.end(), [&](const std::string& p) { return p.find(text) != std::string::npos; }) - all.begin();
    };
    ASSERT_LT(first("can never"), static_cast<long>(all.size()));
    EXPECT_LT(first("connections.txt:1: expected"), first("can never"));
}

// A screen's picture or a map's music that is gone or cut short is a problem, in plain words too.
TEST_F(CheckCommandTest, AScreensPictureAndTheMusicHaveToBeThere) {
    const auto problems = [&] { return ContentTools::Texts(ContentTools::CheckAll()); };
    const auto only = [&](const std::string& starts, const std::string& plain) {
        const auto all = problems();
        ASSERT_EQ(all.size(), 1u) << testing::PrintToString(all);
        EXPECT_EQ(all[0].rfind(starts, 0), 0u) << all[0];
        EXPECT_NE(FriendlyErrors::Plain(all[0]).find(plain), std::string::npos) << FriendlyErrors::Plain(all[0]);
    };
    ASSERT_EQ(problems(), std::vector<std::string>{});
    const fs::path real = fs::u8path(std::string(RPGENGINE_SOURCE_DIR)) / "Resources" / "UI" / "PaperPage.png";
    fs::create_directories(dir / "UI");
    fs::copy_file(real, dir / "UI" / "PaperPage.png");
    fs::resize_file(dir / "UI" / "PaperPage.png", fs::file_size(real) / 2);
    only("UI/PaperPage.png: can't load ", "The picture PaperPage.png, which the game draws its screens with, can't be opened");
    fs::remove(dir / "UI" / "PaperPage.png");

    std::ofstream(dir / "data" / "bgm_mapping.json") << R"({"DEFAULT": "", "NTUT": "/audio/bgm/Gone.mp3", "wood": "/audio/bgm/Gone.mp3"})";
    only("bgm_mapping.json: NTUT, wood: there is no music file \"/audio/bgm/Gone.mp3\"", "The music Gone.mp3 isn't there. It should play on NTUT, wood");
    std::ofstream(dir / "data" / "bgm_mapping.json") << R"({"DEFAULT": "/audio/bgm/Gone.mp3"})";
    only("bgm_mapping.json: DEFAULT: ", "It should play on every map without music of its own: put");

    // Without the other folder nothing of the kind is there: each picture is named, and the music the code falls back to.
    std::ofstream(dir / "data" / "bgm_mapping.json") << "{}";
    fs::remove(dir / "assets-from.txt");
    ResourcePaths::Detail::UseRoot(dir.generic_u8string());
    const auto all = problems();
    for (const auto& name : ContentTools::ScreenPictures())
        EXPECT_EQ(std::count(all.begin(), all.end(), "UI/" + name + ": not there, and the game draws its screens with it"), 1) << name;
    EXPECT_EQ(std::count_if(all.begin(), all.end(), [](const std::string& p) { return p.rfind("bgm_mapping.json: no \"DEFAULT\", so ", 0) == 0; }), 1);
}

// The list --check goes by is what the engine's code draws.
TEST(ScreenPicturesTest, AreTheOnesInTheEnginesCode) {
    std::set<std::string> inCode;
    const std::regex picture("\"/?UI/([^\"]+\\.png)\"", std::regex::icase);
    for (const auto& file : fs::directory_iterator(fs::u8path(std::string(RPGENGINE_SOURCE_DIR) + "/engine/src"))) {
        std::ifstream in(file.path());
        for (std::string line; std::getline(in, line);)
            for (std::sregex_iterator it(line.begin(), line.end(), picture), end; it != end; ++it) inCode.insert((*it)[1]);
    }
    const auto& checked = ContentTools::ScreenPictures();
    EXPECT_EQ(inCode, std::set<std::string>(checked.begin(), checked.end()));
}

TEST(ScreenPicturesTest, ThePlayersAreTheOnesInTheEnginesCode) {
    std::set<std::string> inCode;
    const std::regex picture("CHAR_DIR \\+ \"([^\"]+\\.png)\"");
    std::ifstream in(fs::u8path(std::string(RPGENGINE_SOURCE_DIR) + "/engine/src/Player.cpp"));
    for (std::string line; std::getline(in, line);)
        for (std::sregex_iterator it(line.begin(), line.end(), picture), end; it != end; ++it) inCode.insert((*it)[1]);
    const auto checked = ContentTools::PlayerPictures();
    EXPECT_EQ(inCode, std::set<std::string>(checked.begin(), checked.end()));
}

// Without connections.txt no door leads anywhere. A game of one map without doors needs none.
TEST_F(CheckCommandTest, MissingConnectionsAreAProblem) {
    std::vector<std::string> errors;
    const auto missing = [&] {
        const auto all = ContentTools::CheckWarps(MapCatalog::Load(dir.generic_u8string(), errors));
        return std::count(all.begin(), all.end(), "connections.txt: missing, so no door leads anywhere") > 0;
    };
    EXPECT_FALSE(missing());
    fs::remove(dir / "maps" / "connections.txt");
    EXPECT_TRUE(missing());
    EXPECT_EQ(Check(1), 1);
    fs::remove_all(dir / "maps");
    fs::create_directories(dir / "maps");
    std::ofstream(dir / "maps" / "Only_ground.csv") << "0,0\n";
    std::ofstream(dir / "maps" / "Only_props.csv") << "-1,-1\n";
    EXPECT_FALSE(missing());
    std::ofstream(dir / "maps" / "Only_props.csv") << "-1,990\n";
    EXPECT_TRUE(missing());
    std::ofstream(dir / "maps" / "Only_props.csv") << "-1,-1\n";
    std::ofstream(dir / "maps" / "Other_ground.csv") << "0,0\n";
    std::ofstream(dir / "maps" / "Other_props.csv") << "-1,-1\n";
    EXPECT_TRUE(missing());
}

// Somebody hands out a coin every time: the story has no end. The last line
// says that not everything was checked, what the search was busy with, and
// who hands it out; the exit code is neither "fine" nor "problems".
TEST_F(CheckCommandTest, AStoppedSearchIsntOk) {
    Append("items.json", "items", R"({"id": 260, "name": "Coin", "texture": "Axe_Item.png", "category": "GENERAL"})");
    Append("npcs.json", "npcs", R"({"id": 160, "texture": "Student1", "dialogue": [{"lines": ["A coin."]}], "then": [{"give_item": "Coin"}]})");
    const fs::path props = dir / "maps" / "PlayerHouse_props.csv";
    std::vector<std::string> rows;
    {
        std::ifstream in(props);
        for (std::string row; std::getline(in, row);) rows.push_back(row);
    }
    ASSERT_GT(rows.size(), 3u);
    const size_t from = rows[3].find(',') + 1;
    rows[3].replace(from, rows[3].find(',', from) - from, "160");
    {
        std::ofstream out(props);
        for (const auto& row : rows) out << row << '\n';
    }

    EXPECT_EQ(Check(300), 3) << shown.str();
    for (const char* part : {"no problems", "not everything was checked", "300 moves", "the item \"Coin\"", "talk to NPC 160 on PlayerHouse", "--full"})
        EXPECT_NE(LastLine().find(part), std::string::npos) << part << ": " << LastLine();
    EXPECT_EQ(LastLine().find("OK"), std::string::npos) << LastLine();
}

// CheckAll's findings are data: what --check prints, apart.
TEST_F(CheckCommandTest, FindingsHaveASeverityAFileAndALine) {
    using ContentTools::Finding;
    AddAProblem();
    std::vector<Finding> found;
    std::ofstream(dir / "maps" / "connections.txt") << "nonsense\n";
    const std::vector<Finding> problems = ContentTools::CheckAll([&](const Finding& f) { found.push_back(f); });
    const auto find = [&](const std::string& file) {
        return std::find_if(found.begin(), found.end(), [&](const Finding& f) { return f.file == file; });
    };
    ASSERT_NE(find("triggers.json"), found.end());
    EXPECT_EQ(find("triggers.json")->severity, Finding::Severity::PROBLEM);
    EXPECT_EQ(find("triggers.json")->message, "trigger \"bad\": then[0]: unknown effect \"no_such_effect\"");
    ASSERT_NE(find("connections.txt"), found.end());
    EXPECT_EQ(find("connections.txt")->line, 1);
    ASSERT_NE(find("props.json"), found.end());   // three too tall for the culling margin
    EXPECT_EQ(find("props.json")->severity, Finding::Severity::WARNING);
    // Returned: the problems, in the same order.
    found.erase(std::remove_if(found.begin(), found.end(), [](const Finding& f) { return f.severity == Finding::Severity::WARNING; }), found.end());
    EXPECT_EQ(ContentTools::Texts(problems), ContentTools::Texts(found));
}

// The search plays on after an ending that ends the game, so what one cuts off isn't noticed: that is said.
TEST_F(CheckCommandTest, SaysThatItPlayedOnAfterAGameOver) {
    json story;
    std::ifstream(dir / "data" / "story.json") >> story;
    Append("triggers.json", "triggers", R"({"id": "over", "on": "MapEntered", "map": "NTUT", "once": true, "then": [{"ending": "gone"}]})");
    for (const bool goOn : {false, true}) {
        SCOPED_TRACE(goOn);
        story["endings"] = {{{"id", "gone"}, {"title", "Gone"}, {"goOn", goOn}, {"pages", {{{"lines", {"Gone."}}}}}}};
        std::ofstream(dir / "data" / "story.json") << story.dump(1);
        shown.str("");
        EXPECT_EQ(Check(StorySearch::CHECK_MOVES), 0) << shown.str();
        EXPECT_EQ(shown.str().find("\nnote: the story was played on after the endings that end the game (gone): ") != std::string::npos, !goOn) << shown.str();
        EXPECT_EQ(LastLine().rfind("OK: no problems", 0), 0u) << LastLine();
    }
}

// The search buys nothing. Where a rule asks for what a shop sells or takes it,
// the last line says so, with who sells it; other goods change nothing.
TEST_F(CheckCommandTest, OnlyAShopWhoseGoodsARuleAsksForIsntOk) {
    NoSellPrices();
    Append("items.json", "items", R"({"id": 260, "name": "Lamp", "texture": "Axe_Item.png", "category": "GENERAL", "buyPrice": 5})");
    Append("items.json", "items", R"({"id": 261, "name": "Oil", "texture": "Axe_Item.png", "category": "GENERAL", "buyPrice": 5})");
    Append("npcs.json", "npcs", R"({"id": 160, "texture": "Student1", "then": [{"shop": [{"itemName": "Lamp"}, {"itemName": "Oil"}]}]})");
    Place160();

    const fs::path triggers = dir / "data" / "triggers.json", as = dir / "triggers_before.json";
    fs::copy_file(triggers, as);
    struct Case {
        const char* trigger;
        int code;
    };
    // A trigger that waits for ItemObtained asks for the thing too: buying emits it.
    for (const Case& c : {Case{R"({"id": "none", "on": "MapEntered", "map": "NTUT", "once": true, "then": [{"say": "Hm."}]})", 0},
                          Case{R"({"id": "got", "on": "ItemObtained", "item": "Lamp", "once": true, "then": [{"say": "Hm."}]})", 3},
                          Case{R"({"id": "asks", "on": "MapEntered", "map": "NTUT", "once": true, "if": [{"has_item": "Lamp"}], "then": [{"say": "Hm."}]})", 3},
                          Case{R"({"id": "takes", "on": "MapEntered", "map": "NTUT", "once": true, "then": [{"take_item": "Lamp"}]})", 3}}) {
        SCOPED_TRACE(c.trigger);
        fs::copy_file(as, triggers, fs::copy_options::overwrite_existing);
        Append("triggers.json", "triggers", c.trigger);
        shown.str("");
        EXPECT_EQ(Check(StorySearch::CHECK_MOVES), c.code) << shown.str();
        if (c.code == 0) {
            EXPECT_EQ(LastLine().rfind("OK: no problems", 0), 0u) << LastLine();
            continue;
        }
        EXPECT_NE(LastLine().find("INCOMPLETE: no problems"), std::string::npos) << LastLine();
        EXPECT_NE(LastLine().find("what shops sell wasn't bought: the item \"Lamp\" (NPC 160 (Student1) on PlayerHouse then)"), std::string::npos)
            << LastLine();
        EXPECT_EQ(LastLine().find("Oil"), std::string::npos) << LastLine();
    }
}

// The search sells nothing either. Where the player can sell a thing that a rule
// asks for or takes, the last line says so; what a shop has to sell doesn't matter.
TEST_F(CheckCommandTest, OnlyAThingARuleAsksForThatCanBeSoldIsntOk) {
    NoSellPrices();
    Append("items.json", "items", R"({"id": 260, "name": "Lamp", "texture": "Axe_Item.png", "category": "GENERAL", "buyPrice": 5})");
    Append("npcs.json", "npcs", R"({"id": 160, "texture": "Student1"})");
    Place160();
    const std::string shop = R"(, {"shop": [{"itemName": "Lamp"}]})", soldOut = R"(, {"shop": [{"itemName": "Lamp", "quantity": 0}]})";
    const std::string asks = R"("if": [{"has_item": "Key"}], "then": [{"say": "Hm."}])", takes = R"("then": [{"take_item": "Key"}])",
                      neither = R"("then": [{"say": "Hm."}])";
    struct Case {
        std::string shop, trigger;
        int sellPrice, code;
    };
    const fs::path data = dir / "data", before = dir / "before";
    fs::copy(data, before);
    for (const Case& c : {Case{shop, asks, 800, 3}, Case{soldOut, asks, 800, 3}, Case{shop, takes, 800, 3}, Case{shop, neither, 800, 0},
                          Case{shop, asks, 0, 0}, Case{"", asks, 800, 0}}) {
        SCOPED_TRACE(c.shop + c.trigger + std::to_string(c.sellPrice));
        for (const auto& file : fs::directory_iterator(before)) fs::copy_file(file, data / file.path().filename(), fs::copy_options::overwrite_existing);
        Append("items.json", "items", R"({"id": 261, "name": "Key", "texture": "Axe_Item.png", "category": "GENERAL", "sellPrice": )" + std::to_string(c.sellPrice) + "}");
        json npcs;
        std::ifstream(data / "npcs.json") >> npcs;
        npcs["npcs"].back()["then"] = json::parse(R"([{"if": [{"not_flag": "key"}], "then": [{"set_flag": "key"}, {"give_item": "Key"}]})" + c.shop + "]");
        std::ofstream(data / "npcs.json") << npcs.dump(1);
        Append("triggers.json", "triggers", R"({"id": "key", "on": "MapEntered", "map": "NTUT", "once": true, )" + c.trigger + "}");
        shown.str("");
        EXPECT_EQ(Check(StorySearch::CHECK_MOVES), c.code) << shown.str();
        EXPECT_EQ(LastLine().find("not everything was checked: what the player can sell wasn't sold: \"Key\"") != std::string::npos, c.code == 3)
            << LastLine();
    }
}

// A shop doesn't offer what has no buyPrice: a warning says so, wherever the shop is opened.
TEST_F(CheckCommandTest, AShopThatListsAThingWithoutAPriceIsAWarning) {
    Append("items.json", "items", R"({"id": 262, "name": "Letter", "texture": "Axe_Item.png", "category": "GENERAL"})");
    Append("items.json", "items", R"({"id": 263, "name": "Stamp", "texture": "Axe_Item.png", "category": "GENERAL", "buyPrice": 0, "sellPrice": 5})");
    Append("npcs.json", "npcs", R"({"id": 160, "texture": "Student1", "then": [{"shop": [{"itemName": "Letter"}, {"itemName": "Axe_Item"}]}]})");
    Append("triggers.json", "triggers", R"({"id": "stall", "on": "MapEntered", "map": "NTUT", "then": [{"say": "Hm."},
        {"if": [{"has_item": "Axe_Item"}], "then": [{"shop": [{"itemName": "Letter"}, {"itemName": "Stamp"}, {"itemName": "Letter"}]}]}]})");
    Append("dialogues.json", "dialogues", R"({"id": "wares", "start": "a", "nodes": {
        "a": {"lines": ["?"], "then": [{"shop": [{"itemName": "Stamp"}]}]}}})");
    std::vector<std::string> warnings;
    const auto problems = ContentTools::CheckAll([&](const ContentTools::Finding& f) {
        if (f.Text().find("buyPrice") == std::string::npos) return;
        EXPECT_EQ(f.severity, ContentTools::Finding::Severity::WARNING) << f.Text();
        warnings.push_back(f.Text());
    });
    EXPECT_EQ(ContentTools::Texts(problems), std::vector<std::string>{});
    EXPECT_EQ(warnings, (std::vector<std::string>{
                            "npcs.json: NPC 160: then[0]: shop: \"Letter\" has no buyPrice above 0, so the shop doesn't offer it",
                            "triggers.json: trigger \"stall\": then[1].then[0]: shop: \"Letter\", \"Stamp\" have no buyPrice above 0, so the shop doesn't offer them",
                            "dialogues.json: dialogue \"wares\": node \"a\": then[0]: shop: \"Stamp\" has no buyPrice above 0, so the shop doesn't offer it"}));
}

TEST_F(CheckCommandTest, FullPlaysPastTheLimit) {
    EXPECT_EQ(Check(5), 3);
    shown.str("");
    EXPECT_EQ(Check(5, true), 0) << shown.str();
    EXPECT_EQ(LastLine().rfind("OK: no problems", 0), 0u) << LastLine();
}

TEST_F(ContentToolsTest, CheckImagesNamesTheField) {
    Fixture f;
    f.images.problems[f.Root() + "/props/Box.png"] = "grayscale PNG";
    f.images.sizes.erase(f.Root() + "/tiles/Grass1.png");
    f.images.problems[f.Root() + "/npcs/Chief_Down.png"] = "skewed";
    std::vector<std::string> errors;
    const auto found = ContentTools::CheckImages(MapCatalog::Load(f.Root(), errors), f.images);
    auto has = [&](const std::string& s) { return std::find(found.begin(), found.end(), s) != found.end(); };
    EXPECT_TRUE(has("props.json: prop 7: textures[0] \"Box.png\": grayscale PNG"));
    EXPECT_TRUE(has("tiles.json: tile 0: texture \"Grass1.png\": can't load " + f.Root() + "/tiles/Grass1.png"));
    EXPECT_TRUE(has("npcs.json: NPC 103: texture \"Chief_Down.png\": skewed"));
}

TEST_F(ContentToolsTest, WarpCellsAreChecked) {
    Fixture f;
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    EXPECT_EQ(ContentTools::CheckWarps(catalog),
              (std::vector<std::string>{
                  "connections.txt:2: T 0 0 -> X 1 1: T 0 0 has no door (990) next to it, so the warp can never trigger",
                  "connections.txt:4: T 3 2 -> X 1 1: T 3 2 is not walkable (prop 999 WALL), so the warp can never trigger",
                  "connections.txt:6: X 2 0 -> T 3 2: it lands on a cell that is not walkable (prop 999 WALL)"}));
    // The same words as the preview, and typos in both names of a line.
    f.Connections("T 2 0 -> X 99 9\nnonsense\nOffise 1 1 -> Nowhere 2 2\n");
    EXPECT_EQ(ContentTools::CheckWarps(catalog),
              (std::vector<std::string>{
                  "connections.txt:2: expected \"src x y -> dst x y\"",
                  "connections.txt:1: T 2 0 -> X 99 9: 99 9 is outside X, which is 3x2 cells (x 0-2, y 0-1)",
                  "connections.txt:3: Offise 1 1 -> Nowhere 2 2: there is no map \"Offise\"",
                  "connections.txt:3: Offise 1 1 -> Nowhere 2 2: there is no map \"Nowhere\""}));
}

TEST_F(ContentToolsTest, EveryRuleKindIsDocumented) {
    // The schema and the story report are built from these descriptions.
    for (const auto& kinds : {rules.Get().ConditionKinds(), rules.Get().EffectKinds()})
        for (const auto& kind : kinds) {
            if (kind == "all" || kind == "any" || kind == "not" || kind == "if") continue;   // built in
            const KindInfo* info = rules.Get().Info(kind);
            ASSERT_NE(info, nullptr) << kind << " has no Describe() call";
            EXPECT_FALSE(info->summary.empty()) << kind;
            EXPECT_FALSE(info->argument.empty()) << kind;
        }
}

// Forms and the schema take each argument's type from its ArgSpec.
TEST_F(ContentToolsTest, EveryKindHasATypedArgument) {
    for (const auto& kinds : {rules.Get().ConditionKinds(), rules.Get().EffectKinds()})
        for (const auto& kind : kinds) {
            if (kind == "all" || kind == "any" || kind == "not" || kind == "if") continue;   // built in
            const KindInfo* info = rules.Get().Info(kind);
            ASSERT_NE(info, nullptr) << kind;
            EXPECT_NE(info->spec.type, ArgSpec::Type::JSON) << kind << " has no typed argument";
            if (info->spec.type == ArgSpec::Type::NAME || info->spec.type == ArgSpec::Type::NAMES) {
                EXPECT_FALSE(info->spec.names.empty()) << kind << " doesn't say where its names come from";
            }
        }
}

TEST_F(ContentToolsTest, EveryEventIsDescribed) {
    for (const auto& type : rules.Get().EventTypes()) {
        const EventInfo* info = rules.Get().Event(type);
        ASSERT_NE(info, nullptr) << type << " has no DescribeEvent() call";
        EXPECT_FALSE(info->summary.empty()) << type;
        std::vector<std::string> keys;
        for (const auto& field : info->fields) {
            keys.push_back(field.key);
            EXPECT_NE(field.type, ArgSpec::Type::JSON) << type << "." << field.key;
        }
        EXPECT_EQ(keys, *rules.Get().EventFields(type)) << type;
    }
}

TEST_F(ContentToolsTest, SchemaTypesFollowArgSpec) {
    const json triggers = ContentTools::TriggersSchema(rules.Get());
    const json& conditions = triggers["definitions"]["condition"]["properties"];
    EXPECT_TRUE(conditions["has_item"].contains("anyOf"));
    EXPECT_EQ(conditions["case_outcome"]["enum"], json({"solved", "weak", "wrong"}));
    EXPECT_EQ(conditions["flag"]["type"], "string");
    EXPECT_EQ(triggers["definitions"]["effect"]["properties"]["shop"]["items"]["required"], json({"itemName"}));
    // A FlagChanged trigger's "value" is a boolean, its "flag" a name.
    bool typed = false;
    for (const auto& rule : triggers["properties"]["triggers"]["items"]["allOf"])
        if (rule["if"]["properties"]["on"]["const"] == "FlagChanged") {
            EXPECT_EQ(rule["then"]["properties"]["value"]["type"], "boolean");
            EXPECT_EQ(rule["then"]["properties"]["flag"]["type"], "string");
            typed = true;
        }
    EXPECT_TRUE(typed);
    // No names from the data files: they would make the committed schemas stale.
    for (const auto& [name, schema] : ContentTools::AllSchemas(rules)) {
        const std::string text = schema.dump();
        for (const char* data : {"red_ink", "met_ta1", "professor\"", "StudentCard"})
            EXPECT_EQ(text.find(data), std::string::npos) << name << " names " << data;
    }
}

// Resources/schemas is generated: regenerate with
//   RPGEngine --schema Resources/schemas
TEST_F(ContentToolsTest, CommittedSchemasMatchTheRules) {
    for (const auto& [name, generated] : ContentTools::AllSchemas(rules)) {
        const std::string file = name + ".schema.json";
        std::ifstream f(fs::u8path(ResourcePath("/schemas/" + file)));
        ASSERT_TRUE(f.is_open()) << file;
        EXPECT_EQ(json::parse(f), generated)
            << "Resources/schemas/" << file << " is out of date: run RPGEngine --schema Resources/schemas";
    }
}

TEST_F(ContentToolsTest, SchemasListEveryKindAndEvent) {
    const json npcs = ContentTools::NpcsSchema(rules.Get());
    const json& effects = npcs["definitions"]["effect"]["properties"];
    for (const auto& kind : rules.Get().EffectKinds()) EXPECT_TRUE(effects.contains(kind)) << kind;
    const json& conditions = npcs["definitions"]["condition"]["properties"];
    for (const auto& kind : rules.Get().ConditionKinds()) EXPECT_TRUE(conditions.contains(kind)) << kind;
    EXPECT_EQ(ContentTools::TriggersSchema(rules.Get())["properties"]["triggers"]["items"]["properties"]["on"]["enum"],
              json(rules.Get().EventTypes()));
}

TEST_F(ContentToolsTest, StoryReportFollowsFlagsAndClues) {
    const std::string report = ContentTools::StoryReport(rules);
    EXPECT_NE(report.find("None: everything that is read is set somewhere."), std::string::npos) << report;
    // The case files on the office table set took_case_file; NPC 115 reads it.
    const auto row = report.find("| `took_case_file` |");
    ASSERT_NE(row, std::string::npos);
    const std::string line = report.substr(row, report.find('\n', row) - row);
    EXPECT_NE(line.find("NPC 116"), std::string::npos) << line;
    EXPECT_NE(line.find("NPC 115"), std::string::npos) << line;
    // A clue added by a trigger.
    EXPECT_NE(report.find("| `ta_handed_over_card` | trigger \"first_clue\" then |"), std::string::npos);
    EXPECT_NE(report.find("```mermaid"), std::string::npos);
}

// The lines of a report's section, from its heading to the next.
static std::vector<std::string> Section(const std::string& report, const std::string& heading) {
    std::vector<std::string> lines;
    auto at = report.find("\n## " + heading + "\n");
    if (at == std::string::npos) return lines;
    std::istringstream in(report.substr(at + 1));
    std::string line;
    std::getline(in, line);
    while (std::getline(in, line) && line.rfind("## ", 0) != 0) lines.push_back(line);
    return lines;
}

static std::string Row(const std::string& report, const std::string& name) {
    const auto row = report.find("| `" + name + "` |");
    return row == std::string::npos ? "" : report.substr(row, report.find('\n', row) - row);
}

TEST_F(ContentToolsTest, StoryReportCountsFlagOnInteractOnlyWithSight) {
    const std::string report = ContentTools::StoryReport(rules);
    // NPC 101 has no sightRange: its flagOnInteract never happens, so it isn't a setter...
    EXPECT_EQ(Row(report, "met_ta1").find("flagOnInteract"), std::string::npos) << Row(report, "met_ta1");
    // ...and is listed as doing nothing.
    bool listed = false;
    for (const auto& line : Section(report, "Does nothing"))
        listed = listed || (line.find("NPC 101 (TA0)") != std::string::npos && line.find("met_ta1") != std::string::npos);
    EXPECT_TRUE(listed) << report;
    // An NPC that can see sets it when it walks up.
    size_t setters = 0;
    for (const auto& line : Section(report, "Flags"))
        for (size_t at = line.find(" flagOnInteract"); at != std::string::npos; at = line.find(" flagOnInteract", at + 1)) ++setters;
    EXPECT_EQ(setters, 6u);
}

TEST_F(ContentToolsTest, StoryReportLinksNpcToItsDialogueTree) {
    const std::string report = ContentTools::StoryReport(rules);
    const std::string row = Row(report, "professor");
    EXPECT_NE(row.find("NPC 140 (Professor)"), std::string::npos) << row;
    EXPECT_NE(report.find("NPC_140__Professor__on_"), std::string::npos);   // and an edge in the graph
}

TEST_F(ContentToolsTest, StoryReportReadsTheCaseProof) {
    const std::string report = ContentTools::StoryReport(rules);
    EXPECT_NE(Row(report, "red_ink").find("case.json proof"), std::string::npos) << Row(report, "red_ink");
    EXPECT_NE(Row(report, "questioned_professor").find("case.json suspect \"professor\" if"), std::string::npos);
    for (const auto& line : Section(report, "Set but never read")) {
        EXPECT_EQ(line.find("red_ink"), std::string::npos) << line;
        EXPECT_EQ(line.find("screen `"), std::string::npos) << line;   // nothing reads screens
    }
}

// story.json's situations are a topic of their own: set by the file, read by
// the `after` of others; nobody needs to react to one, so none is "never read".
TEST_F(ContentToolsTest, StoryReportListsSituations) {
    const std::string report = ContentTools::StoryReport(rules);
    EXPECT_FALSE(Section(report, "Situations").empty());
    const std::string row = Row(report, "on_campus");
    EXPECT_EQ(row.rfind("| `on_campus` | story.json | situation \"bill_questioned\" after", 0), 0u) << row;
    EXPECT_NE(Row(report, "questioned_professor").find("situation \"professor_questioned\" when"), std::string::npos);
    for (const auto& line : Section(report, "Set but never read")) EXPECT_EQ(line.find("situation `"), std::string::npos) << line;
}

TEST_F(ContentToolsTest, StoryReportShowsEveryTrigger) {
    const std::string report = ContentTools::StoryReport(rules);
    size_t rows = 0;
    for (const auto& line : Section(report, "Triggers")) rows += line.rfind("| `", 0) == 0;
    EXPECT_EQ(rows, 19u);
    EXPECT_NE(Row(report, "first_clue").find("DialogueEnded | npc 101"), std::string::npos) << Row(report, "first_clue");
    EXPECT_NE(Row(report, "exam_office_cabinets"), "");   // only says something
}

TEST_F(ContentToolsTest, StoryReportMermaidHasNoInnerQuotes) {
    const std::string report = ContentTools::StoryReport(rules);
    const auto start = report.find("```mermaid");
    ASSERT_NE(start, std::string::npos);
    std::istringstream in(report.substr(start, report.find("```", start + 3) - start));
    std::string line;
    int labels = 0;
    while (std::getline(in, line))
        for (size_t open = line.find("[\""); open != std::string::npos; open = line.find("[\"", open + 1)) {
            const auto close = line.find("\"]", open + 2);
            ASSERT_NE(close, std::string::npos) << line;
            EXPECT_EQ(line.substr(open + 2, close - open - 2).find('"'), std::string::npos) << line;
            ++labels;
        }
    EXPECT_GT(labels, 20);
}

TEST_F(ContentToolsTest, MapTextShowsNpcsAndWarps) {
    std::string error;
    const std::string text = ContentTools::MapText("StartLab", error);
    EXPECT_TRUE(error.empty()) << error;
    EXPECT_NE(text.find("StartLab (13x13)"), std::string::npos) << text;
    EXPECT_NE(text.find("N (3, 3) NPC 119"), std::string::npos) << text;
    EXPECT_NE(text.find("W (4, 11) warp to StartTown"), std::string::npos) << text;

    ContentTools::MapText("Nowhere", error);
    EXPECT_NE(error.find("no map \"Nowhere\""), std::string::npos);
}

TEST_F(ContentToolsTest, CheckMapsAgreesWithTheMapPreview) {
    Fixture f;
    f.Map("A", "0,0\n0,0\n", "-1,5a\n-1,-1\n\n\n");   // a typo; blank lines at the end are fine
    f.Map("B", "0,77\n0,0\n", "-1,-1\n\n-1,-1\n");     // an unknown tile; a blank line inside
    std::vector<std::string> errors;
    const MapCatalog catalog = MapCatalog::Load(f.Root(), errors);
    const auto found = ContentTools::CheckMaps(catalog);
    const std::vector<std::string> expected = {
        "A_props.csv:1: not a number: \"5a\" at A (x 1, y 0) = line 1, field 2",
        "B_props.csv:2: this row has 0 cells, the others have 2",
        "B_ground.csv:1: unknown id 77 at B (x 1, y 0) = line 1, field 2",
        "T_props.csv:2: unknown id 5620 at T (x 1, y 1) = line 2, field 2"};
    EXPECT_EQ(found, expected);
}

TEST_F(ContentToolsTest, CheckImagesLooksAtEveryLookOfAnNpc) {
    Fixture f;
    f.Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Chief", "looks": [{"texture": "Chief_Wet"}]}]})");
    std::vector<std::string> errors;
    EXPECT_EQ(ContentTools::CheckImages(MapCatalog::Load(f.Root(), errors), f.images),
              std::vector<std::string>{"npcs.json: NPC 103: no sprite for texture \"Chief_Wet\" (the game draws Grant)"});
}

TEST_F(ContentToolsTest, ItemsCanHaveTheirOwnWordsWhenFound) {
    const auto file = std::filesystem::temp_directory_path() / "rpgengine_items_found.json";
    std::ofstream(file) << R"({"items": [{"id": 1, "name": "Test shell", "found": ["A shell.", "It hums."]}, {"id": 2, "name": "Test stone"}]})";
    ItemDatabase::Load(file.u8string());
    std::filesystem::remove(file);
    EXPECT_EQ(ItemDatabase::GetProperties("Test shell").FoundLines(), (std::vector<std::string>{"A shell.", "It hums."}));
    EXPECT_EQ(ItemDatabase::GetProperties("Test stone").FoundLines(), std::vector<std::string>{"Obtained 1x Test stone!"});
}

TEST_F(ContentToolsTest, CheckImagesReportsCorruptNpcImages) {
    Fixture f;
    const std::string npcs = f.Root() + "/npcs/";
    f.images.corrupt = {npcs + "Foo_Down.png", npcs + "Chief_Down2.png"};
    std::vector<std::string> errors;
    const auto found = ContentTools::CheckImages(MapCatalog::Load(f.Root(), errors), f.images);
    EXPECT_EQ(found, (std::vector<std::string>{
                         "npcs.json: NPC 103: texture \"Chief_Down2.png\": can't load " + npcs + "Chief_Down2.png",
                         "npcs.json: NPC 105: texture \"Foo_Down.png\": can't load " + npcs + "Foo_Down.png"}));
}

// --compare-dumps: two runs' PNG dumps, paired by path.
TEST_F(ContentToolsTest, CompareDumpsReportsDifferences) {
    const fs::path dir = fs::temp_directory_path() / "rpgengine_compare_dumps";
    fs::remove_all(dir);
    for (const char* run : {"before/talk", "after/talk"}) fs::create_directories(dir / run);
    auto save = [&](const fs::path& file, const Rgba& img) {
        std::string error;
        ASSERT_TRUE(PngIO::SavePng(img, file.u8string(), error)) << error;
    };
    const Rgba grey = Rgba::Blank(8, 6, 0xFF808080);
    Rgba dot = grey;
    dot.px[3 * 8 + 2] = 0xFF8080A0;
    save(dir / "before/talk/same.png", grey);
    save(dir / "after/talk/same.png", grey);
    save(dir / "before/talk/dot.png", grey);
    save(dir / "after/talk/dot.png", dot);
    save(dir / "before/talk/gone.png", grey);
    const std::string before = (dir / "before").u8string(), after = (dir / "after").u8string();

    std::ostringstream out;
    EXPECT_EQ(ContentTools::CompareDumps(before, after, 0, out), 1);
    EXPECT_NE(out.str().find("talk/dot.png: 1 pixel(s) differ, by up to 32, in 2,3 to 2,3\n"), std::string::npos) << out.str();
    EXPECT_NE(out.str().find("talk/gone.png: only in " + before), std::string::npos) << out.str();
    EXPECT_NE(out.str().find("DIFFERENT: 1 identical, 0 within 0 pixel(s), 2 problem(s)"), std::string::npos) << out.str();

    fs::remove(dir / "before/talk/gone.png");
    std::ostringstream allowed;
    EXPECT_EQ(ContentTools::CompareDumps(before, after, 1, allowed), 0);   // --max-pixels 1
    EXPECT_NE(allowed.str().find("(allowed)"), std::string::npos) << allowed.str();
    EXPECT_NE(allowed.str().find("SAME: 1 identical, 1 within 1 pixel(s), 0 problem(s)"), std::string::npos);

    std::ostringstream missing;
    EXPECT_EQ(ContentTools::CompareDumps(before, (dir / "nowhere").u8string(), 0, missing), 2);
    const std::vector<ToolSpec> specs = {{"--compare-dumps", 2, 2, {}, {"--max-pixels"}}};
    EXPECT_EQ(ParseCommandLine({"--compare-dumps", "a", "b", "--max-pixels", "200"}, specs).error, "");
    EXPECT_EQ(ParseCommandLine({"--compare-dumps", "a", "b", "--max-pixels", "x"}, specs).error,
              "--compare-dumps: --max-pixels needs a number of pixels, such as 200");
    fs::remove_all(dir);
}
