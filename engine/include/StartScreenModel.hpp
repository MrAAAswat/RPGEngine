#pragma once
// What the Studio's start screen does, without drawing it: the list of games, making one, opening
// one, exporting one. What reaches outside (starting programs, making folders) comes in as
// StartScreenWork, so tests give their own.
#include "Job.hpp"
#include "RecentGames.hpp"

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

struct StartScreenWork {
    std::function<std::string()> documents;                                                       // where new games are proposed
    std::function<std::string(const std::string& folder, const std::string& title)> problem;      // why no game can be made there
    std::function<std::string(const std::string& folder, const std::string& title)> make;         // "" when made
    std::function<std::string(const std::string& title)> newSaves;                                // a new name for a game's saves
    // Starts the Studio with these arguments. Null, with `error`, if it can't.
    std::function<std::unique_ptr<Job>(const std::vector<std::string>& args, std::string& error)> start;
};

class StartScreenModel {
public:
    enum class Form { NONE, NEW, EXPORT };
    struct Message {
        std::string text;
        std::vector<std::string> lines;   // the problems an export found
        std::string folder;               // "Show the folder", if not ""
        bool bad = false;
    };

    StartScreenModel(RecentGames games, StartScreenWork work);

    const std::vector<RecentGame>& Games() const { return m_Games.All(); }
    void Refresh() { m_Games.LookLater(); }   // Poll shows what is found
    bool Looking() const { return m_Games.Looking(); }
    const Message& Said() const { return m_Said; }
    void Forget() { m_Said = {}; }

    Form Open() const { return m_Form; }
    void Close();

    // ---- New game: a title and the folder it goes in ----
    void AskNew();
    std::string title, place;         // what is typed; the game's folder is made in `place`
    std::string NewFolder() const;    // place/<the title as a folder's name>; "" while there is no title
    std::string NewProblem() const;   // why it can't be made yet, in words; "" if it can
    bool Make();                      // makes it and opens it in the editor

    // ---- A game of the list, or a folder from outside ----
    bool OpenFolder(const std::string& chosen);   // the game's folder or its Resources; put first on the list
    void Edit(const std::string& folder);
    void Play(const std::string& folder);
    void Mend(const std::string& folder);
    void TakeOff(const std::string& folder);
    // The title (or folder, if the titles are the same) of another game with this one's saves: one is a copy of
    // the other. Only for the one opened last; "" for the other and for games with saves of their own.
    std::string CopyOf(const std::string& folder) const;
    void OwnSaves(const std::string& folder);

    // ---- Export ----
    void AskExport(const std::string& folder);
    const RecentGame& Exporting() const { return m_Exporting; }
    std::string exportTo;
    void Export(bool anyway);
    bool Busy() const { return m_Export != nullptr; }
    bool MayAnyway() const { return m_MayAnyway; }   // the last export was stopped by problems

    // The window is being closed: false, once, while an export is on its way.
    bool MayClose();

    // Asks the programs that were started how they are. True if there is something new to draw.
    bool Poll();

private:
    void Say(std::string text, bool bad = false);
    void Start(const std::string& folder, const std::string& what, std::vector<std::string> args);
    void Exported();

    RecentGames m_Games;
    StartScreenWork m_Work;
    Message m_Said;
    Form m_Form = Form::NONE;
    RecentGame m_Exporting;
    std::unique_ptr<Job> m_Export;
    bool m_MayAnyway = false, m_AskedAnyway = false, m_AskedToClose = false;
    struct Running {
        std::string folder, title, what;
        std::unique_ptr<Job> job;
    };
    std::vector<Running> m_Running;
};
