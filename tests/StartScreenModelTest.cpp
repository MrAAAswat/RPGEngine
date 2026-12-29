// What the Studio's start screen does, with programs that only pretend to run.
#include "StartScreenModel.hpp"
#include "TestHelpers.hpp"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using Texts = std::vector<std::string>;

namespace {

struct FakeRun {
    Texts args;
    bool done = false;
    int code = 0;
    std::string output, errors;
};

class FakeJob : public Job {
public:
    explicit FakeJob(std::shared_ptr<FakeRun> run) : m_Run(std::move(run)) {}
    bool Done() override { return m_Run->done; }
    int Code() const override { return m_Run->code; }
    std::string Output() const override { return m_Run->output; }
    std::string Errors() const override { return m_Run->errors; }

private:
    std::shared_ptr<FakeRun> m_Run;
};

class StartScreenModelTest : public ::testing::Test {
protected:
    StartScreenModelTest() : dir(fs::temp_directory_path() / "start_screen") {
        fs::remove_all(dir);
        fs::create_directories(dir);
        base = dir.generic_u8string();
        StartScreenWork work;
        work.documents = [this] { return base + "/games"; };
        work.problem = [this](const std::string& folder, const std::string&) {
            return fs::exists(fs::u8path(folder)) ? "taken: " + folder.substr(base.size()) : std::string();
        };
        work.make = [this](const std::string& folder, const std::string& title) {
            if (cantMake) return std::string("the disk is full");
            Game(folder, title);
            return std::string();
        };
        work.newSaves = [](const std::string&) { return std::string("new-saves-0000"); };
        work.start = [this](const Texts& args, std::string& error) -> std::unique_ptr<Job> {
            if (cantStart) {
                error = "no such program";
                return nullptr;
            }
            runs.push_back(std::make_shared<FakeRun>());
            runs.back()->args = args;
            return std::make_unique<FakeJob>(runs.back());
        };
        model = std::make_unique<StartScreenModel>(RecentGames(base + "/studio.json"), work);
    }
    ~StartScreenModelTest() override {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    static void Game(const std::string& folder, const std::string& title, const std::string& saves = "s-1") {
        fs::create_directories(fs::u8path(folder + "/Resources/data"));
        std::ofstream(fs::u8path(folder + "/Resources/data/game.json"))
            << R"({"title": ")" + title + R"(", "saves": ")" + saves + R"(", "start": {"map": "M", "x": 0, "y": 0}})";
    }
    std::string Listed(const std::string& title) {
        const std::string folder = base + "/games/" + title;
        Game(folder, title, "s-" + std::to_string(runs.size()));
        EXPECT_TRUE(model->OpenFolder(folder));
        return folder;
    }
    void End(int code, const std::string& output = "", const std::string& errors = "") {
        runs.back()->done = true;
        runs.back()->code = code;
        runs.back()->output = output;
        runs.back()->errors = errors;
        EXPECT_TRUE(model->Poll());
    }

    fs::path dir;
    std::string base;
    bool cantStart = false, cantMake = false;
    std::vector<std::shared_ptr<FakeRun>> runs;
    std::unique_ptr<StartScreenModel> model;
};

}  // namespace

TEST_F(StartScreenModelTest, ANewGameIsMadeAndOpenedInTheEditor) {
    model->AskNew();
    EXPECT_EQ(model->place, base + "/games");
    EXPECT_EQ(model->NewProblem(), "Give your game a title.");
    EXPECT_FALSE(model->Make());
    model->title = "???";
    EXPECT_EQ(model->NewProblem(), "The title needs a letter or a number.");
    model->title = "Who: Me?";
    EXPECT_EQ(model->NewFolder(), base + "/games/Who Me");
    EXPECT_EQ(model->NewProblem(), "");
    EXPECT_TRUE(model->Make());
    EXPECT_EQ(model->Open(), StartScreenModel::Form::NONE);
    ASSERT_EQ(runs.size(), 1u);
    EXPECT_EQ(runs[0]->args, (Texts{"--game", base + "/games/Who Me", "--map-view", "--edit", "--simple"}));
    ASSERT_EQ(model->Games().size(), 1u);
    EXPECT_EQ(model->Games()[0].title, "Who: Me?");
    EXPECT_FALSE(model->Said().bad);

    model->AskNew();   // the title is taken now
    EXPECT_EQ(model->title, "");
    model->title = "Who Me";
    EXPECT_EQ(model->NewProblem(), "taken: /games/Who Me");
    model->place = "somewhere";
    EXPECT_NE(model->NewProblem().find("Browse..."), std::string::npos);
}

TEST_F(StartScreenModelTest, AGameThatCouldntBeMadeKeepsTheForm) {
    cantMake = true;
    model->AskNew();
    model->title = "A";
    model->place = base + "/games/";
    EXPECT_EQ(model->NewFolder(), base + "/games/A");
    EXPECT_FALSE(model->Make());
    EXPECT_EQ(model->Said().text, "The game wasn't made: the disk is full");
    EXPECT_TRUE(model->Said().bad);
    EXPECT_EQ(model->Open(), StartScreenModel::Form::NEW);
    EXPECT_TRUE(runs.empty());
}

TEST_F(StartScreenModelTest, ANewGameIsListedAlsoIfTheEditorDoesntStart) {
    cantStart = true;
    model->AskNew();
    model->title = "A";
    EXPECT_TRUE(model->Make());
    EXPECT_TRUE(model->Said().bad);
    ASSERT_EQ(model->Games().size(), 1u);
    EXPECT_EQ(model->Games()[0].title, "A");
}

TEST_F(StartScreenModelTest, ClosingDuringAnExportAsksOnce) {
    const std::string game = Listed("A");
    EXPECT_TRUE(model->MayClose());
    model->AskExport(game);
    model->Export(false);
    EXPECT_FALSE(model->MayClose());
    EXPECT_NE(model->Said().text.find("still being exported"), std::string::npos);
    EXPECT_TRUE(model->MayClose());
}

TEST_F(StartScreenModelTest, PathsAreWholeAndWrittenOneWay) {
    Game(base + "/A", "A");
    EXPECT_FALSE(model->OpenFolder("A"));
    EXPECT_NE(model->Said().text.find("all of the folder's path"), std::string::npos);
    EXPECT_FALSE(model->OpenFolder(base + "/\xE9"));   // Latin-1, not UTF-8
    EXPECT_TRUE(model->Games().empty());
    EXPECT_TRUE(model->OpenFolder(base + "/x/../A/"));
    ASSERT_EQ(model->Games().size(), 1u);
    EXPECT_EQ(model->Games()[0].folder, base + "/A");
}

TEST_F(StartScreenModelTest, PlainWordsOnlyTheFirstTime) {
    const std::string game = Listed("A");
    model->Edit(game);
    EXPECT_EQ(runs.back()->args.back(), "--simple");
    fs::create_directories(fs::u8path(game + "/mapview"));
    std::ofstream(fs::u8path(game + "/mapview/studio.ini")) << "x";
    model->Edit(game);
    EXPECT_EQ(runs.back()->args.back(), "--edit");
    model->Play(game);
    EXPECT_EQ(runs.back()->args, (Texts{"--game", game}));
}

TEST_F(StartScreenModelTest, OpensAGamesFolderOrItsResources) {
    Game(base + "/A", "A");
    EXPECT_TRUE(model->OpenFolder(base + "/A/Resources"));
    ASSERT_EQ(model->Games().size(), 1u);
    EXPECT_EQ(model->Games()[0].folder, base + "/A");
    EXPECT_FALSE(model->OpenFolder(base));
    EXPECT_NE(model->Said().text.find("There is no game in"), std::string::npos);
    EXPECT_FALSE(model->OpenFolder(base + "/A/Resources/data/game.json"));
    EXPECT_NE(model->Said().text.find("isn't a folder"), std::string::npos);
    EXPECT_EQ(model->Games().size(), 1u);
}

TEST_F(StartScreenModelTest, ACopyIsAskedAboutOnce) {
    Game(base + "/A", "A", "same-1");
    Game(base + "/A copy", "A", "same-1");
    Game(base + "/B", "B", "same-1");
    model->OpenFolder(base + "/A");
    EXPECT_EQ(model->CopyOf(base + "/A"), "");
    model->OpenFolder(base + "/A copy");
    EXPECT_EQ(model->CopyOf(base + "/A copy"), "the game in " + base + "/A");
    EXPECT_EQ(model->CopyOf(base + "/A"), "");
    model->Edit(base + "/A");   // to the front, and still the first
    EXPECT_EQ(model->CopyOf(base + "/A"), "");
    EXPECT_EQ(model->CopyOf(base + "/A copy"), "the game in " + base + "/A");
    EXPECT_EQ(RecentGames(base + "/studio.json").SharesSaves(base + "/A"), "");   // also the next time
    model->OwnSaves(base + "/A copy");
    EXPECT_FALSE(model->Said().bad);
    EXPECT_EQ(model->CopyOf(base + "/A copy"), "");
    model->OpenFolder(base + "/B");
    EXPECT_EQ(model->CopyOf(base + "/B"), "A");
}

TEST_F(StartScreenModelTest, MendingSpeaksOfTheOldFileOnlyIfThereWasOne) {
    const std::string game = Listed("A");
    fs::create_directories(fs::u8path(game + "/Resources/maps"));
    std::ofstream(fs::u8path(game + "/Resources/maps/Hall_ground.csv")) << "0,0\n";
    std::ofstream(fs::u8path(game + "/Resources/maps/Hall_props.csv")) << "-1,-1\n";
    std::ofstream(fs::u8path(game + "/Resources/data/tiles.json")) << R"({"tiles": [{"id": 0, "texture": "F.png", "walkable": true}]})";
    std::ofstream(fs::u8path(game + "/Resources/data/game.json")) << "{";
    model->Mend(game);
    EXPECT_FALSE(model->Said().bad) << model->Said().text;
    EXPECT_NE(model->Said().text.find("mapview/backup"), std::string::npos);
    for (const bool empty : {false, true}) {
        fs::remove(fs::u8path(game + "/Resources/data/game.json"));
        if (empty) std::ofstream(fs::u8path(game + "/Resources/data/game.json"));
        model->Mend(game);
        EXPECT_FALSE(model->Said().bad) << model->Said().text;
        EXPECT_EQ(model->Said().text.find("mapview/backup"), std::string::npos);
    }
}

TEST_F(StartScreenModelTest, AGameThatIsGoneIsntStarted) {
    const std::string game = Listed("A");
    fs::remove_all(fs::u8path(game));
    model->Play(game);
    EXPECT_TRUE(runs.empty());
    EXPECT_NE(model->Said().text.find("can't be found"), std::string::npos);
    EXPECT_NE(model->Games()[0].problem, "");
}

TEST_F(StartScreenModelTest, AProgramThatFailsIsSaid) {
    const std::string game = Listed("A");
    cantStart = true;
    model->Play(game);
    EXPECT_EQ(model->Said().text, "Couldn't play A: no such program");
    cantStart = false;
    model->Play(game);
    EXPECT_FALSE(model->Poll());
    End(1, "", "[2026] [info] log\ngame.json: start.map: there is no maps/M_ground.csv\r\n");
    EXPECT_EQ(model->Said().text, "A stopped with a problem.");
    EXPECT_EQ(model->Said().lines, Texts{"game.json: start.map: there is no maps/M_ground.csv"});
    model->Edit(game);
    End(0);
    EXPECT_EQ(model->Said().text, "");
}

TEST_F(StartScreenModelTest, AnExportSaysWhereItIs) {
    const std::string game = Listed("A");
    model->AskExport(game);
    EXPECT_EQ(model->exportTo, base);
    model->Export(false);
    EXPECT_TRUE(model->Busy());
    EXPECT_EQ(runs.back()->args, (Texts{"--export", game, "--to", base, "--simple"}));
    model->AskNew();   // not while it works
    EXPECT_EQ(model->Open(), StartScreenModel::Form::EXPORT);
    End(0, "warning: a map has no music\nnote: it is large\nexported to " + base + "/A 2\n");
    EXPECT_FALSE(model->Busy());
    EXPECT_EQ(model->Said().folder, base + "/A 2");
    EXPECT_EQ(model->Said().lines, Texts{"it is large"});
    EXPECT_FALSE(model->Said().bad);
    EXPECT_EQ(model->Open(), StartScreenModel::Form::NONE);
}

TEST_F(StartScreenModelTest, AnExportWithProblemsMayGoOnAnyway) {
    const std::string game = Listed("A");
    model->AskExport(game);
    model->Export(false);
    End(1, "Anna can't be reached\nwarning: x\n", "not exported: the check found problems (--anyway exports the game with them)\n");
    EXPECT_TRUE(model->MayAnyway());
    EXPECT_EQ(model->Said().lines, Texts{"Anna can't be reached"});
    EXPECT_EQ(model->Open(), StartScreenModel::Form::EXPORT);
    model->Export(true);
    EXPECT_EQ(runs.back()->args.back(), "--anyway");
    End(1, "Anna can't be reached\n", "not exported: the disk is full\n");   // not the check's doing
    EXPECT_EQ(model->Said().text, "A wasn't exported:");
    EXPECT_EQ(model->Said().lines, Texts{"the disk is full"});
    EXPECT_FALSE(model->MayAnyway());
    model->Export(false);
    End(-1073741819);
    EXPECT_EQ(model->Said().text, "A wasn't exported: the export stopped before it was done.");
    model->exportTo = "";
    model->Export(false);
    EXPECT_FALSE(model->Busy());
}
