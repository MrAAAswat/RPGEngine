// A value of the wrong type in a data file is a mistake like any other: --check names the file and
// the field, and nothing ends with an exception. Every distinct field of every data file of the
// game gets one, then null, in a copy of its files, and so does the file as a whole; what --check
// runs is run on it (without the story search, which plays what the loaders kept).
#include "ContentTools.hpp"
#include "ItemDatabase.hpp"
#include "TestHelpers.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <set>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

// One field: its first place in the file, and the path all its places share
// ("/npcs/*/movement/type").
struct Field {
    std::string path;
    json::json_pointer at;
};

// The objects whose keys are names (of nodes, things shown, flags, endings, maps), not fields.
bool HoldsNames(const std::string& file, const std::string& path) {
    static const std::set<std::string> paths{"dialogues.json /dialogues/*/nodes", "dialogues.json /dialogues/*/nodes/*/present",
                                             "story.json /flags", "case.json /endings", "display.json /lighting/maps",
                                             "bgm_mapping.json "};
    return paths.count(file + " " + path) > 0;
}

void FindFields(const std::string& file, const json& value, const Field& field, std::set<std::string>& seen, std::vector<Field>& out) {
    if (!field.path.empty() && seen.insert(field.path).second) out.push_back(field);
    if (value.is_array())
        for (size_t i = 0; i < value.size(); ++i) FindFields(file, value[i], {field.path + "/*", field.at / i}, seen, out);
    if (value.is_object())
        for (const auto& [key, inner] : value.items())
            FindFields(file, inner, {field.path + "/" + (HoldsNames(file, field.path) ? "*" : key), field.at / key}, seen, out);
}

// Why nothing is said about a field, whatever it holds; "" if something has to be.
std::string NotRead(const std::string& path) {
    if (path == "/$schema") return "for the text editor: the schema it checks the file with";
    if (path == "/_comment") return "a note for whoever opens the file";
    if (path.rfind("/npcs/*/flags", 0) == 0) return "lines by flag as before phase 4: \"dialogue\" took their place";
    return "";
}

// A value no field like this one takes. (Not text for a list: text may stand for a list of one,
// such as a dialogue node's only line.)
json Wrong(const json& value) {
    if (value.is_boolean()) return "yes";
    if (value.is_number()) return "x";
    return 7;
}

// Does the message name the field? As a word of its own, set off as names are ("x": or .x: or
// "x"), not as part of another.
bool Names(const std::string& message, const std::string& name) {
    const std::string before = " \"./", after = ":\".[ ";
    for (size_t at = message.find(name); at != std::string::npos; at = message.find(name, at + 1)) {
        const size_t end = at + name.size();
        if (at > 0 && before.find(message[at - 1]) != std::string::npos && end < message.size() && after.find(message[end]) != std::string::npos)
            return true;
    }
    return name.empty();   // the file as a whole
}

// The last name in the place's path: what the message has to say.
std::string NameOf(json::json_pointer at) {
    while (!at.empty() && at.back().find_first_not_of("0123456789") == std::string::npos) at.pop_back();
    return at.empty() ? "" : at.back();
}

// A file's fields are shared out over `of` tests, since each takes a run of the checks.
struct Share {
    const char* file;
    size_t part, of;
};
void PrintTo(const Share& s, std::ostream* out) { *out << s.file << " " << s.part << " of " << s.of; }

std::vector<Share> Shares() {
    const std::vector<std::pair<const char*, size_t>> files = {
        {"bgm_mapping.json", 1}, {"case.json", 5}, {"clues.json", 2}, {"dialogues.json", 6}, {"display.json", 3}, {"items.json", 3},
        {"npcs.json", 12},       {"props.json", 6}, {"story.json", 5}, {"tiles.json", 2},     {"triggers.json", 6}, {"zones.json", 3}};
    std::vector<Share> shares;
    for (const auto& [file, of] : files)
        for (size_t part = 1; part <= of; ++part) shares.push_back({file, part, of});
    return shares;
}

class WrongTypesTest : public ::testing::TestWithParam<Share> {
protected:
    void SetUp() override {
        const std::string real = ResourcePaths::Root();
        m_Dir = fs::temp_directory_path() /
                ("rpgengine_wrong_types_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(m_Dir);
        for (const char* folder : {"data", "maps"}) fs::copy(fs::u8path(real) / folder, m_Dir / folder, fs::copy_options::recursive);
        std::ofstream(m_Dir / "assets-from.txt") << real << "\n";   // the pictures
        m_Real = ResourcePaths::Detail::UseRoot(m_Dir.generic_u8string());
    }
    void TearDown() override {
        ResourcePaths::Detail::UseRoot(m_Real);
        ItemDatabase::Load(ResourcePath("/data/items.json"));   // for the tests after this one
        std::error_code ec;
        fs::remove_all(m_Dir, ec);
    }
    void Write(const std::string& file, const json& content) { std::ofstream(m_Dir / "data" / file, std::ios::binary) << content.dump(2); }

    // Runs the checks with `wrong` at the field: they have to name it.
    void Try(const std::string& file, const json& content, const Field& field, const json& wrong) {
        json broken = content;
        broken[field.at] = wrong;
        Write(file, broken);
        const std::string what = file + " " + field.at.to_string() + " = " + wrong.dump();
        std::vector<std::string> problems;
        try {
            problems = ContentTools::Texts(ContentTools::CheckAll());
        } catch (const std::exception& e) {
            ADD_FAILURE() << what << ": " << e.what();
            return;
        }
        const std::string name = NameOf(field.at), last = field.at.empty() ? "" : field.at.back();
        const bool named = std::any_of(problems.begin(), problems.end(), [&](const std::string& p) {
            if (p.rfind(file + ":", 0) != 0) return false;
            const std::string said = p.substr(file.size());
            // One of a list: its place will do ("entry 3: ...").
            return Names(said, name) || (last != name && Names(said, "entry " + last));
        });
        std::string all;
        for (const auto& p : problems) all += "\n    " + p;
        EXPECT_TRUE(named) << what << ": no problem of " << file << " names " << name << (all.empty() ? "" : ":") << all;
    }

    fs::path m_Dir;
    std::string m_Real;
};

}  // namespace

TEST_P(WrongTypesTest, IsNamedByTheChecks) {
    const std::string file = GetParam().file;
    ASSERT_EQ(ContentTools::Texts(ContentTools::CheckAll()), std::vector<std::string>{}) << "the copy as it is";
    std::ifstream in(m_Dir / "data" / file, std::ios::binary);
    const json content = json::parse(in);
    std::vector<Field> fields{{"", json::json_pointer()}};   // the file as a whole
    std::set<std::string> seen;
    FindFields(file, content, {"", json::json_pointer()}, seen, fields);
    ASSERT_GT(fields.size(), 1u);

    for (size_t i = GetParam().part - 1; i < fields.size(); i += GetParam().of) {
        const Field& field = fields[i];
        if (!NotRead(field.path).empty()) continue;
        for (const json& wrong : {Wrong(content[field.at]), json()}) Try(file, content, field, wrong);
    }
}

INSTANTIATE_TEST_SUITE_P(DataFiles, WrongTypesTest, ::testing::ValuesIn(Shares()), [](const auto& test) {
    const std::string file = test.param.file;
    return file.substr(0, file.find('.')) + (test.param.of > 1 ? "_" + std::to_string(test.param.part) : "");
});

TEST(WrongTypesFilesTest, EveryDataFileIsTried) {
    const std::vector<Share> shares = Shares();
    for (const auto& entry : fs::directory_iterator(fs::u8path(ResourcePaths::Root() + "/data"))) {
        const std::string file = entry.path().filename().u8string();
        EXPECT_TRUE(std::any_of(shares.begin(), shares.end(), [&](const Share& s) { return file == s.file; }))
            << file << " isn't in Shares";
    }
}
