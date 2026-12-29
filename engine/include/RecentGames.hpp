#pragma once
// The start screen's list of games: studio.json in the Studio's own folder, paths only ("games"), the last
// opened first, and in the order they came to the list ("joined"). Titles are read from each game.json. It never touches a game's files. No SDL.
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct RecentGame {
    std::string folder;    // the game's, absolute
    std::string title;     // its game.json's, else the folder's name
    std::string saves;     // "" if game.json doesn't say
    std::string problem;   // why it can't be opened, in words; "" if it can
    bool canMend = false;  // its game.json is what is wrong
    bool noFile = false;   // ... because it isn't there, or is empty: nothing to keep
};

class RecentGames {
public:
    // Read at once; a broken file is kept as a copy beside it. `look`: at each game's files too, else
    // LookLater does it: a drive that isn't answering can take many seconds.
    explicit RecentGames(std::string file, bool look = true);

    const std::vector<RecentGame>& All() const { return m_Games; }
    bool WasBroken() const { return m_Broken; }   // the file couldn't be read, so the list began empty
    void Refresh();                               // the list and the files of each game again, now
    void LookLater();                             // the same in a thread; Poll takes what it found
    bool Looking() const { return m_Looking != nullptr; }
    bool Poll();                                  // true if something changed
    void Renew(const std::string& folder);        // this game's files again, now
    // To the front; a folder is there once, however it is written. "" or why the list wasn't saved.
    std::string Add(const std::string& folder);
    std::string Remove(const std::string& folder);
    // A game with this one's `saves` that was on the list before it, so this one is the copy. "" if none.
    std::string SharesSaves(const std::string& folder) const;
    // The list's entry; looked at now if it isn't on the list.
    RecentGame Find(const std::string& folder) const;
    static bool CanBeListed(const std::string& folder);   // false: its name isn't UTF-8 (Linux), so no file can hold it
    static RecentGame Look(const std::string& folder);
    static bool Same(const std::string& a, const std::string& b);

private:
    struct List {
        std::vector<std::string> games, joined;
    };
    List Read();   // what the file says now: another Studio may have written it
    std::string Change(const std::function<void(List&)>& change);
    void Show(const List& list, bool look);   // games already known aren't looked at again

    struct Looks;   // what the thread has found so far
    std::string m_File;
    std::string m_Bytes;   // the file as last read or written
    std::vector<RecentGame> m_Games;
    std::vector<std::string> m_Joined;   // their folders
    std::shared_ptr<Looks> m_Looking;
    unsigned m_Changes = 0;   // of m_Games; what a thread found before the last one may be old
    bool m_Broken = false;
};
