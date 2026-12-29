// Export: the folder with a game that is given to somebody. No window: whether it runs is
// tests/ExportedGame.cmake's.
#include "GameExport.hpp"
#include "GameFolder.hpp"
#include "TestHelpers.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>

namespace fs = std::filesystem;
using Texts = std::vector<std::string>;

namespace {

class GameExportTest : public ::testing::Test {
protected:
    // Mine/Resources is the game, Lent/ the folder its assets-from.txt names, Studio/ what the export
    // takes of the Studio's.
    void SetUp() override {
        const std::string test = ::testing::UnitTest::GetInstance()->current_test_info()->name();
        m_Dir = fs::temp_directory_path() / fs::u8path("export é 中 " + test);
        fs::remove_all(m_Dir);
        Write("Mine/Resources/assets-from.txt", "../../Lent\n");
        Write("Mine/Resources/maps/Room_ground.csv", "0\n");
        Write("Mine/Resources/maps/Room_props.csv", "-1\n");
        Data("tiles.json", R"({"tiles": [{"id": 0, "texture": "Floor.png"}]})");
        Data("props.json", R"({"props": [{"id": 7, "textures": ["Box.png", "Lamp.png"]}]})");
        Data("npcs.json", R"({"npcs": [{"id": 103, "texture": "Cook", "looks": [{"texture": "Cook_Wet"}]}]})");
        Data("items.json", R"({"items": [{"id": 300, "name": "Card", "texture": "Card.png", "shopTexture": "CardBig.png"}]})");
        Data("bgm_mapping.json", R"({"DEFAULT": "", "Room": "/audio/bgm/Room.mp3"})");
        Write("Lent/about.txt", "");   // the folder is there
        Write("Studio/Player.exe", "player");
        Write("Studio/shaders/Base.vert", "shader");
        Write("Studio/licences/SDL.txt", "licence");
        game.title = "The Old Library";
        game.saves = "the-old-library-3f9a";
    }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(m_Dir, ec);
    }

    void Write(const std::string& file, const std::string& text) const {
        const fs::path path = m_Dir / fs::u8path(file);
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << text;
    }
    void Data(const std::string& file, const std::string& text) const { Write("Mine/Resources/data/" + file, text); }
    std::string Read(const std::string& file) const {
        std::ifstream in(m_Dir / fs::u8path(file), std::ios::binary);
        return {std::istreambuf_iterator<char>(in), {}};
    }
    std::string Path(const std::string& name) const { return (m_Dir / fs::u8path(name)).generic_u8string(); }
    bool Has(const std::string& name) const { return fs::exists(m_Dir / fs::u8path(name)); }
    // What a folder holds, dot files too.
    Texts In(const std::string& folder) const {
        Texts names;
        if (Has(folder))
            for (const auto& entry : fs::directory_iterator(m_Dir / fs::u8path(folder))) names.push_back(entry.path().filename().u8string());
        std::sort(names.begin(), names.end());
        return names;
    }
    GameExport::From Parts() const { return {Path("Mine/Resources"), Path("Studio/Player.exe"), Path("Studio/shaders"), Path("Studio/licences")}; }
    GameExport::Result Export(const std::string& into = "Out") const { return GameExport::Export(Parts(), game, Path(into)); }
    static bool Notes(const GameExport::Result& result, const std::string& text) {
        return std::any_of(result.notes.begin(), result.notes.end(), [&](const std::string& n) { return n.find(text) != std::string::npos; });
    }

    fs::path m_Dir;
    GameFile game;
};

}  // namespace

TEST_F(GameExportTest, HoldsTheGameAndNothingOfItsMaking) {
    Write("Mine/mapview/saves/save_slot_0.json", "{}");
    Write("Mine/Resources/mapview/studio.ini", "x");
    Write("Mine/Resources/.copied-by-build", "");
    Write("Mine/Resources/data/.npcs.json.swp", "x");
    Write("Mine/Resources/.git/config", "x");
    const auto result = Export();
    ASSERT_EQ(result.error, "");
    EXPECT_EQ(result.folder, Path("Out/The Old Library"));
    EXPECT_EQ(In("Out"), (Texts{"The Old Library"}));
    EXPECT_EQ(In("Out/The Old Library"), (Texts{"READ ME.txt", "Resources", "The Old Library.exe", "licences", "ptsd-assets"}));
    EXPECT_EQ(In("Out/The Old Library/Resources"), (Texts{"data", "maps"}));
    EXPECT_EQ(In("Out/The Old Library/Resources/data"), (Texts{"bgm_mapping.json", "items.json", "npcs.json", "props.json", "tiles.json"}));
    EXPECT_EQ(Read("Out/The Old Library/The Old Library.exe"), "player");
    EXPECT_EQ(Read("Out/The Old Library/ptsd-assets/shaders/Base.vert"), "shader");
    EXPECT_EQ(Read("Out/The Old Library/licences/SDL.txt"), "licence");
    EXPECT_EQ(Read("Out/The Old Library/Resources/data/npcs.json"), Read("Mine/Resources/data/npcs.json"));
#ifndef _WIN32
    EXPECT_NE(fs::status(m_Dir / "Out/The Old Library/The Old Library.exe").permissions() & fs::perms::owner_exec, fs::perms::none);
#endif
}

TEST_F(GameExportTest, ReadMeSaysHowToPlayAndWhereSavesAre) {
    ASSERT_EQ(Export().error, "");
    const std::string text = Read("Out/The Old Library/READ ME.txt");
    for (const char* part : {"open \"The Old Library.exe\"", "the-old-library-3f9a", "\"licences\""}) EXPECT_NE(text.find(part), std::string::npos) << part;
#ifdef _WIN32
    EXPECT_NE(text.find("More info"), std::string::npos);
    for (size_t at = text.find('\n'); at != std::string::npos; at = text.find('\n', at + 1)) ASSERT_EQ(text[at - 1], '\r');
#endif
}

TEST_F(GameExportTest, CopiesWhatTheGameTakesFromTheOtherFolder) {
    for (const char* file : {"tiles/Floor.png", "tiles/Unused.png", "props/Box.png", "props/Lamp.png", "props/Card.png", "items/CardBig.png",
                             "npcs/Cook_Down.png", "npcs/Cook_Left3.png", "npcs/Cook_Wet_Down.png", "npcs/Other_Down.png", "npcs/Grant_Down.png",
                             "UI/Cursor.png", "UI/more/Box.png", "UI/.hidden", "player/run1.png", "Fonts/text.ttf", "audio/bgm/Room.mp3",
                             "audio/bgm/Route 1.mp3", "data/display.json", "data/story.json", "maps/Other_ground.csv"})
        Write(std::string("Lent/") + file, "lent");
    Write("Mine/Resources/props/Box.png", "own");
    const Texts used = {"Fonts/text.ttf",     "UI/Cursor.png",        "UI/more/Box.png",    "audio/bgm/Room.mp3", "data/display.json",
                        "items/CardBig.png",  "npcs/Cook_Down.png",   "npcs/Cook_Left3.png", "npcs/Cook_Wet_Down.png", "player/run1.png",
                        "props/Card.png",     "props/Lamp.png",       "tiles/Floor.png"};
    EXPECT_EQ(GameExport::UsedFrom(Path("Mine/Resources")), used);
    ASSERT_EQ(Export().error, "");
    for (const auto& file : used) EXPECT_EQ(Read("Out/The Old Library/Resources/" + file), "lent") << file;
    EXPECT_EQ(Read("Out/The Old Library/Resources/props/Box.png"), "own");
    EXPECT_FALSE(Has("Out/The Old Library/Resources/npcs/Other_Down.png"));
}

TEST_F(GameExportTest, TakesWhatTheCodeFallsBackTo) {
    Data("bgm_mapping.json", R"({})");                              // no DEFAULT: the code's own tune
    Data("tiles.json", R"({"tiles": [{"id": 1, "texture": ""}]})");   // water, seven pictures
    for (const char* file : {"audio/bgm/Route 1.mp3", "npcs/Grant_Down.png", "npcs/Cook_Up.png", "tiles/Water1.png", "tiles/Water7.png"})
        Write(std::string("Lent/") + file, "lent");
    // Cook_Wet has no picture at all, so Grant stands in.
    EXPECT_EQ(GameExport::UsedFrom(Path("Mine/Resources")),
              (Texts{"audio/bgm/Route 1.mp3", "npcs/Cook_Up.png", "npcs/Grant_Down.png", "tiles/Water1.png", "tiles/Water7.png"}));
}

TEST_F(GameExportTest, ABorrowedItemsFilesPicturesComeToo) {
    fs::remove(m_Dir / "Mine/Resources/data/items.json");
    Write("Lent/data/items.json", R"({"items": [{"id": 300, "name": "Card", "shopTexture": "CardBig.png"}]})");
    Write("Lent/items/CardBig.png", "lent");
    EXPECT_EQ(GameExport::UsedFrom(Path("Mine/Resources")), (Texts{"data/items.json", "items/CardBig.png"}));
}

TEST_F(GameExportTest, ABorrowedFolderThatCantBeReadIsAFailure) {
    Write("Lent/UI", "a file");   // can't be listed, on any system
    EXPECT_NE(Export().error.find("can't read the folder"), std::string::npos);
    EXPECT_FALSE(Has("Out"));
}

TEST_F(GameExportTest, NamesMatchLetterForLetter) {
    Write("Lent/props/box.png", "lent");   // props.json says Box.png
    EXPECT_EQ(GameExport::UsedFrom(Path("Mine/Resources")), Texts{});
#ifdef _WIN32
    EXPECT_TRUE(Notes(Export(), "props/Box.png wasn't copied"));   // the game finds it here, so somebody has to say it
#endif
}

TEST_F(GameExportTest, NothingFromOutsideTheFoldersIsCopied) {
    Data("props.json", R"({"props": [{"id": 7, "textures": ["../../../Secret.png", "../props/Lamp.png"]}]})");
    Write("Secret.png", "secret");
    Write("Lent/props/Lamp.png", "lent");
    EXPECT_EQ(GameExport::UsedFrom(Path("Mine/Resources")), (Texts{"props/Lamp.png"}));
    const auto result = Export();
    ASSERT_EQ(result.error, "");
    EXPECT_TRUE(Notes(result, "Secret.png wasn't copied"));
}

TEST_F(GameExportTest, LinksAreNotFollowedOut) {
    Write("Private/diary.txt", "secret");
    const fs::path link = m_Dir / "Mine/Resources/props";
#ifdef _WIN32   // a junction needs no rights, a symbolic link does
    const std::wstring command = L"mklink /J \"" + fs::path(link).make_preferred().wstring() + L"\" \"" +
                                 (m_Dir / "Private").make_preferred().wstring() + L"\" >NUL";
    ASSERT_EQ(_wsystem(command.c_str()), 0);
#else
    fs::create_directory_symlink(m_Dir / "Private", link);
    fs::create_symlink(m_Dir / "Private/diary.txt", m_Dir / "Mine/Resources/data/diary.txt");
#endif
    const auto result = Export();
    EXPECT_EQ(result.error, "");
    EXPECT_FALSE(Has("Out/The Old Library/Resources/props"));
    EXPECT_FALSE(Has("Out/The Old Library/Resources/data/diary.txt"));
    EXPECT_TRUE(Notes(result, "props wasn't copied: it is a link to another folder, so the game will lack the files in it"));
    fs::remove(link);
    EXPECT_EQ(Read("Private/diary.txt"), "secret");
}

TEST_F(GameExportTest, NeverReplacesAnything) {
    ASSERT_EQ(Export().folder, Path("Out/The Old Library"));
    Write("Out/The Old Library/note.txt", "mine");
    EXPECT_EQ(Export().folder, Path("Out/The Old Library 2"));
    EXPECT_EQ(Export().folder, Path("Out/The Old Library 3"));
    EXPECT_EQ(Read("Out/The Old Library/note.txt"), "mine");
    EXPECT_FALSE(Has("Out/The Old Library 2/note.txt"));
    EXPECT_TRUE(Has("Out/The Old Library 2/The Old Library.exe"));
    EXPECT_EQ(In("Out").size(), 3u);
    game.title = "Taken";
    fs::create_directories(m_Dir / "Out/Taken");   // an empty folder is somebody's too
    EXPECT_EQ(Export().folder, Path("Out/Taken 2"));
}

TEST_F(GameExportTest, NamesAreMadeForFiles) {
    game.title = "圖書館: A?";
    EXPECT_EQ(Export().folder, Path("Out/圖書館 A"));
    EXPECT_TRUE(Has("Out/圖書館 A/圖書館 A.exe"));
    game.title = "???";
    EXPECT_EQ(Export().folder, Path("Out/Game"));
    // Without an ending, as on Linux, the program can't have a folder's name.
    Write("Studio/Player", "player");
    GameExport::From parts = Parts();
    parts.program = Path("Studio/Player");
    game.title = "Resources";
    EXPECT_EQ(GameExport::Export(parts, game, Path("Out")).error, "");
    EXPECT_EQ(Read("Out/Resources/Resources Game"), "player");
}

TEST_F(GameExportTest, RefusesAPlaceInTheGamesFolder) {
    const Texts before = In("Mine");
    for (const char* into : {"Mine", "Mine/", "Mine/Resources/data", "Mine/exports/new", "Out/../Mine/x"}) {
        const auto result = Export(into);
        EXPECT_NE(result.error.find("outside the game's own folder"), std::string::npos) << into;
        EXPECT_EQ(result.folder, "") << into;
    }
    EXPECT_EQ(In("Mine"), before);
    EXPECT_EQ(Export("Mine too").error, "");   // beside it, though the name starts the same
}

TEST_F(GameExportTest, AFailureLeavesNothing) {
    GameExport::From parts = Parts();
    parts.licences = Path("Studio/none");   // copied after the game
    auto result = GameExport::Export(parts, game, Path("Out/new/place"));
    EXPECT_NE(result.error.find("licences"), std::string::npos) << result.error;
    EXPECT_EQ(result.folder, "");
    EXPECT_FALSE(Has("Out"));

    Write("Kept/own.txt", "mine");
    result = GameExport::Export(parts, game, Path("Kept"));
    EXPECT_NE(result.error, "");
    EXPECT_EQ(In("Kept"), (Texts{"own.txt"}));

    result = Export("Kept/own.txt");   // a file, not a folder
    EXPECT_NE(result.error, "");
    EXPECT_EQ(Read("Kept/own.txt"), "mine");

    Write("Mine/Resources/assets-from.txt", "../../Gone\n");
    EXPECT_NE(Export().error.find("assets-from.txt"), std::string::npos);
    EXPECT_FALSE(Has("Out"));
}

#ifndef _WIN32
// A link that leads nowhere is still somebody's: a failed export leaves it.
TEST_F(GameExportTest, ABrokenLinkOnTheWayStays) {
    const fs::path link = m_Dir / "link";
    fs::create_symlink(m_Dir / "gone", link);
    for (const char* into : {"link", "link/", "link/new/place"}) {
        EXPECT_NE(Export(into).error.find("is a link to a place that isn't there"), std::string::npos) << into;
        EXPECT_TRUE(fs::is_symlink(fs::symlink_status(link))) << into;
        EXPECT_FALSE(Has("gone")) << into;
    }
}
#endif

// The repository's sample takes everything but its data from the main game.
TEST_F(GameExportTest, TheSampleTakesWhatItNeeds) {
    const std::string sample = std::string(RPGENGINE_SOURCE_DIR) + "/games/sample/Resources";
    const Texts used = GameExport::UsedFrom(sample);
    const std::set<std::string> files(used.begin(), used.end());
    for (const char* file : {"tiles/Grass1.png", "tiles/HouseFloor.png", "props/Plant1.png", "props/Axe_Item.png", "items/Axe_Item.png",
                             "npcs/ShopKeeper_Down.png", "UI/PaperPage.png", "player/character_000.png", "Fonts/micross.ttf"})
        EXPECT_EQ(files.count(file), fs::exists(fs::u8path(std::string(RPGENGINE_SOURCE_DIR) + "/Resources/" + file)) ? 1u : 0u) << file;
    for (const auto& file : used) EXPECT_NE(file.rfind("maps/", 0), 0u) << file;
}

// Who made what a new game starts with, and what its author may do, stay with it wherever it goes.
TEST_F(GameExportTest, ANewGamesCreditsGoWithIt) {
    const std::string source = RPGENGINE_SOURCE_DIR;
    ASSERT_EQ(GameFolder::New(source + "/games/starter", Path("New"), "The Old Library", 7), "");
    GameExport::From parts = Parts();
    parts.resources = Path("New/Resources");
    const auto result = GameExport::Export(parts, game, Path("Out"));
    ASSERT_EQ(result.error, "");
    std::ifstream in(fs::u8path(source + "/LICENSE"));
    const std::string licence{std::istreambuf_iterator<char>(in), {}};
    ASSERT_NE(licence.find("Permission is hereby granted"), std::string::npos);
    for (const std::string folder : {"New/Resources", "Out/The Old Library/Resources"}) {
        std::string credits = Read(folder + "/CREDITS.txt");
        credits.erase(std::remove(credits.begin(), credits.end(), '\r'), credits.end());
        EXPECT_NE(credits.find(licence), std::string::npos) << folder;
        EXPECT_NE(credits.find("Fonts/OFL.txt"), std::string::npos) << folder;
        EXPECT_TRUE(Has(folder + "/Fonts/OFL.txt")) << folder;
    }
}

#ifdef _WIN32
// The files are copied under a short name first; with the title's they would be too long to open.
TEST_F(GameExportTest, APlaceTooDeepForWindowsIsRefused) {
    game.title = std::string(60, 'T');
    const size_t base = (m_Dir / "x").wstring().size() - 1;
    ASSERT_LT(base, 150u);
    const auto into = [&](size_t length) { return std::string(length - base, 'd'); };
    const auto refused = Export(into(160));   // under the short name all fits; the program would then be at 160 + 1 + 60 + 1 + 64
    EXPECT_NE(refused.error.find("too long for Windows"), std::string::npos) << refused.error;
    EXPECT_FALSE(Has(into(160)));   // nothing is left
    game.title = "T";
    const auto made = Export(into(base + 1));
    EXPECT_EQ(made.error, "");
}
#endif
