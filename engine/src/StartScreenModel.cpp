#include "StartScreenModel.hpp"

#include "FileNames.hpp"
#include "GameMend.hpp"
#include "StudioArgs.hpp"

#include <algorithm>
#include <filesystem>
#include <sstream>

namespace fs = std::filesystem;

namespace {

// The lines a person should read: not the log's ("[2026-12-30 10:00:00.000] [info] ...").
std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty() && line[0] != '[') lines.push_back(line);
    }
    return lines;
}

bool Starts(const std::string& text, const std::string& with) { return text.compare(0, with.size(), with) == 0; }

}  // namespace

StartScreenModel::StartScreenModel(RecentGames games, StartScreenWork work) : m_Games(std::move(games)), m_Work(std::move(work)) {
    if (m_Games.WasBroken())
        Say("The list of your games couldn't be read, so it begins again. The games are where they were: Open a folder... brings each back.", true);
}

void StartScreenModel::Say(std::string text, bool bad) {
    m_Said = {};
    m_Said.text = std::move(text);
    m_Said.bad = bad;
}

void StartScreenModel::Close() {
    if (!Busy()) m_Form = Form::NONE;
}

// ---- New game ----

void StartScreenModel::AskNew() {
    if (Busy()) return;
    Forget();
    m_Form = Form::NEW;
    title.clear();
    if (place.empty()) place = m_Work.documents();
}

std::string StartScreenModel::NewFolder() const {
    const std::string name = FileNames::For(title);
    return name.empty() || place.empty() ? "" : (fs::u8path(place) / fs::u8path(name)).lexically_normal().generic_u8string();
}

std::string StartScreenModel::NewProblem() const {
    if (title.find_first_not_of(" \t") == std::string::npos) return "Give your game a title.";
    if (FileNames::For(title).empty()) return "The title needs a letter or a number.";
    if (place.empty()) return "Choose the folder your game goes in.";
    if (!fs::u8path(place).is_absolute()) return "Choose the folder with Browse..., or type all of its path.";
    return m_Work.problem(NewFolder(), title);
}

bool StartScreenModel::Make() {
    if (!NewProblem().empty()) return false;
    const std::string folder = NewFolder();
    if (const std::string error = m_Work.make(folder, title); !error.empty()) {
        Say("The game wasn't made: " + error, true);
        return false;
    }
    m_Form = Form::NONE;
    m_Games.Add(folder);   // on the list, also if the editor doesn't start
    Edit(folder);
    if (!m_Said.bad) Say("Made " + title + ". It is opening in the editor.");
    return true;
}

// ---- A game ----

bool StartScreenModel::OpenFolder(const std::string& chosen) {
    if (!RecentGames::CanBeListed(chosen)) {
        Say("The name of that folder, or of one it is in, has letters that aren't UTF-8. Rename it, then open it.", true);
        return false;
    }
    if (!fs::u8path(chosen).is_absolute()) {
        Say("Type all of the folder's path, from the drive or the first / on.", true);
        return false;
    }
    std::string folder = fs::u8path(chosen).lexically_normal().generic_u8string();
    if (folder.size() > 1 && folder.back() == '/' && fs::u8path(folder).has_relative_path()) folder.pop_back();
    std::error_code ec;
    if (!fs::is_directory(fs::u8path(folder), ec)) {
        Say(folder + " isn't a folder. Open the folder a game is in.", true);
        return false;
    }
    std::string error, game = folder;
    if (const std::string resources = StudioArgs::ResourcesOf(folder, error); !resources.empty())
        game = fs::u8path(resources).parent_path().generic_u8string();
    else if (!RecentGames::Look(folder).canMend) {   // one with maps and no game.json can be mended
        Say("There is no game in " + folder + ": a game's folder has a file Resources/data/game.json in it.", true);
        return false;
    }
    const std::string unsaved = m_Games.Add(game);
    if (!unsaved.empty()) Say(unsaved, true);
    else Forget();
    return true;
}

void StartScreenModel::Start(const std::string& folder, const std::string& what, std::vector<std::string> args) {
    const RecentGame game = RecentGames::Look(folder);
    if (!game.problem.empty()) {
        m_Games.Renew(folder);
        Say(game.title + " " + game.problem, true);
        return;
    }
    args.insert(args.begin(), {"--game", folder});
    std::string error;
    auto job = m_Work.start(args, error);
    if (!job) {
        Say("Couldn't " + what + " " + game.title + ": " + error, true);
        return;
    }
    m_Running.push_back({folder, game.title, what, std::move(job)});
    if (const std::string unsaved = m_Games.Add(folder); !unsaved.empty()) Say(unsaved, true);
    else Say((what == "edit" ? "Opening " : "Starting ") + game.title + (what == "edit" ? " in the editor." : "."));
}

void StartScreenModel::Edit(const std::string& folder) {
    std::error_code ec;
    std::vector<std::string> args = {"--map-view", "--edit"};
    // Plain words the first time; after that as the editor's View menu says.
    if (!fs::exists(fs::u8path(folder + "/mapview/studio.ini"), ec)) args.push_back("--simple");
    Start(folder, "edit", std::move(args));
}

void StartScreenModel::Play(const std::string& folder) { Start(folder, "play", {}); }

void StartScreenModel::Mend(const std::string& folder) {
    const std::string name = fs::u8path(folder).filename().u8string();
    const std::string error = GameMend::Mend(folder, m_Work.newSaves(name));
    m_Games.Renew(folder);
    if (!error.empty()) Say(name + " couldn't be mended: " + error, true);
    else Say(RecentGames::Look(folder).title + " can be opened again. What its game.json held before is in mapview/backup.");
}

void StartScreenModel::TakeOff(const std::string& folder) {
    const std::string title_ = m_Games.Find(folder).title;
    const std::string error = m_Games.Remove(folder);
    if (!error.empty()) Say(error, true);
    else Say(title_ + " is off the list. Its files are where they were; Open a folder... brings it back.");
}

std::string StartScreenModel::CopyOf(const std::string& folder) const {
    const std::string other = m_Games.SharesSaves(folder);
    if (other.empty()) return "";
    for (const auto& game : Games()) {
        if (game.folder == other) return "";   // opened later: it is the one that is asked
        if (game.folder == folder) break;
    }
    const std::string name = m_Games.Find(other).title;
    return name == m_Games.Find(folder).title ? "the game in " + other : name;
}

void StartScreenModel::OwnSaves(const std::string& folder) {
    const RecentGame game = RecentGames::Look(folder);
    const std::string error = GameMend::OwnSaves(folder, m_Work.newSaves(game.title));
    m_Games.Renew(folder);
    if (!error.empty()) Say(error, true);
    else Say("The " + game.title + " in " + folder + " has saves of its own now. Those made before stay with the other game.");
}

// ---- Export ----

void StartScreenModel::AskExport(const std::string& folder) {
    if (Busy()) return;
    Forget();
    m_MayAnyway = false;
    m_Exporting = RecentGames::Look(folder);
    m_Form = Form::EXPORT;
    if (exportTo.empty()) exportTo = fs::u8path(m_Work.documents()).parent_path().generic_u8string();
}

void StartScreenModel::Export(bool anyway) {
    if (Busy()) return;
    Forget();
    m_MayAnyway = false;
    if (exportTo.empty() || !fs::u8path(exportTo).is_absolute()) {
        Say("Choose the folder the game goes to with Browse..., or type all of its path.", true);
        return;
    }
    std::vector<std::string> args = {"--export", m_Exporting.folder, "--to", exportTo, "--simple"};
    if (anyway) args.push_back("--anyway");
    m_AskedAnyway = anyway;
    m_AskedToClose = false;
    std::string error;
    m_Export = m_Work.start(args, error);
    if (!m_Export) Say("Couldn't export " + m_Exporting.title + ": " + error, true);
}

void StartScreenModel::Exported() {
    static const std::string DONE = "exported to ";
    const std::unique_ptr<Job> job = std::move(m_Export);
    std::vector<std::string> lines = Lines(job->Output());
    if (job->Code() == 0) {
        std::string folder;
        std::vector<std::string> notes;
        for (const auto& line : lines) {
            if (Starts(line, DONE)) folder = line.substr(DONE.size());
            else if (Starts(line, "note: ")) notes.push_back(line.substr(6));
        }
        Say(m_Exporting.title + " is ready to give to a friend: send them the whole folder.");
        m_Said.folder = folder;
        m_Said.lines = notes;
        m_Form = Form::NONE;
        return;
    }
    if (job->Code() == 1) {   // the check's problems, or why it couldn't be written
        const auto notProblem = [](const std::string& line) { return Starts(line, "warning: ") || Starts(line, "note: "); };
        lines.erase(std::remove_if(lines.begin(), lines.end(), notProblem), lines.end());
        static const std::string NOT = "not exported: ";
        std::vector<std::string> errors = Lines(job->Errors());
        for (auto& error : errors)
            if (Starts(error, NOT)) error.erase(0, NOT.size());   // said below
        m_MayAnyway = !lines.empty() && !m_AskedAnyway;
        Say(m_MayAnyway ? m_Exporting.title + " has problems, so it wasn't exported:" : m_Exporting.title + " wasn't exported:", true);
        m_Said.lines = m_MayAnyway ? std::move(lines) : std::move(errors);   // the problems aren't what stopped it
        return;
    }
    Say(m_Exporting.title + " wasn't exported: the export stopped before it was done.", true);
    m_Said.lines = Lines(job->Errors());
}

bool StartScreenModel::MayClose() {
    if (!Busy() || m_AskedToClose) return true;
    m_AskedToClose = true;
    Say(m_Exporting.title + " is still being exported. Close the window again to leave: the export goes on by itself.");
    return false;
}

bool StartScreenModel::Poll() {
    bool changed = m_Games.Poll();
    if (m_Export && m_Export->Done()) {
        Exported();
        changed = true;
    }
    for (auto it = m_Running.begin(); it != m_Running.end();) {
        if (!it->job->Done()) {
            ++it;
            continue;
        }
        if (it->job->Code() != 0) {
            Say(it->what == "edit" ? "The editor of " + it->title + " stopped with a problem."
                                   : it->title + " stopped with a problem.", true);
            m_Said.lines = Lines(it->job->Errors());
        } else if (!m_Said.bad && m_Said.folder.empty()) {
            Forget();   // "Opening ..." is old by now
        }
        m_Games.Renew(it->folder);   // the editor may have given it another title
        it = m_Running.erase(it);
        changed = true;
    }
    return changed;
}
