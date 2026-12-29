#pragma once
// The start screen's list of games: studio.json in the Studio's own folder, paths only, the last
// opened first. Titles are read from each game.json. It never touches a game's files. No SDL.
#include <string>
#include <vector>

struct RecentGame {
    std::string folder;    // the game's, absolute
    std::string title;     // its game.json's, else the folder's name
    std::string saves;     // "" if game.json doesn't say
    std::string problem;   // why it can't be opened, in words; "" if it can
    bool canMend = false;  // its game.json is what is wrong
};

class RecentGames {
public:
    explicit RecentGames(std::string file);   // read at once; a broken file is kept as a copy beside it

    const std::vector<RecentGame>& All() const { return m_Games; }
    void Refresh();   // the files of each game again
    // To the front; a folder is there once, however it is written. "" or why the list wasn't saved.
    std::string Add(const std::string& folder);
    std::string Remove(const std::string& folder);
    // Another game of the list with this one's `saves`: one is a copy of the other. "" if none.
    std::string SharesSaves(const std::string& folder) const;
    static RecentGame Look(const std::string& folder);
    static bool Same(const std::string& a, const std::string& b);

private:
    std::vector<std::string> Read();   // what the file says now: another Studio may have written it
    std::string Write(const std::vector<std::string>& folders);

    std::string m_File;
    std::string m_Bytes;   // the file as last read or written
    std::vector<RecentGame> m_Games;
};
