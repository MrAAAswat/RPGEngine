#pragma once
// The studio (RPGEngine --map-view): one window whose panels (the map, the
// palette, the inspector, problems, history, the story) are docked tabs that
// can be moved, split, closed and opened again from the View menu. Where they
// are is kept in mapview/studio.ini; a screenshot uses the default layout. A
// panel is added with Add and draws itself; ImGui only.
#include "EditorContext.hpp"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// One panel of the studio: a dock window with a title of its own.
class EditorPanel {
public:
    enum class Dock { LEFT, CENTRE, RIGHT, BOTTOM };   // where the default layout puts it

    virtual ~EditorPanel() = default;
    virtual const char* Title() const = 0;   // its tab, and its window's id
    virtual Dock Home() const { return Dock::CENTRE; }
    // Inside its window, when its tab is showing.
    virtual void Draw(EditorContext& context) = 0;

    bool open = true;   // the View menu shows and hides it
};

// A panel drawn by a function: the map viewer's panels share its state.
class FunctionPanel : public EditorPanel {
public:
    FunctionPanel(std::string title, Dock home, std::function<void(EditorContext&)> draw)
        : m_Title(std::move(title)), m_Home(home), m_Draw(std::move(draw)) {}
    const char* Title() const override { return m_Title.c_str(); }
    Dock Home() const override { return m_Home; }
    void Draw(EditorContext& context) override { m_Draw(context); }

private:
    std::string m_Title;
    Dock m_Home;
    std::function<void(EditorContext&)> m_Draw;
};

class EditorShell {
public:
    EditorShell() = default;
    EditorShell(const EditorShell&) = delete;
    EditorShell& operator=(const EditorShell&) = delete;
    ~EditorShell();   // writes the layout and lets go of the file's name

    void Add(std::unique_ptr<EditorPanel> panel);
    EditorPanel* Find(const std::string& title) const;
    // Opens that panel and brings its tab to the front on the next frame.
    void Focus(const std::string& title);
    // Keeps the layout in `path`, read at the first frame. "" (the default):
    // the default layout, kept nowhere. Call before the first frame.
    void KeepLayoutIn(const std::string& path);

    // The whole window: a menu bar (View: each panel, Reset the layout, the switches), the
    // dock space, `status` on the last line, then `overlay` (forms and windows
    // of the panels' own, drawn whichever tabs are showing); then each open panel.
    void Draw(EditorContext& context, const std::string& status, const std::function<void()>& overlay = nullptr);
    // The title of the panel that has the keyboard (its window or one inside it); "" if none.
    std::string FocusedPanel() const;

    // An item of the menu `menu` ("Game"), between View and Help; the menu is there once it has one.
    // While `whyNot` gives a reason it can't be chosen, and pointing at it says why.
    void AddItem(std::string menu, std::string label, std::function<void()> action, std::function<std::string()> whyNot = nullptr);
    // An item of the menu bar's Help menu (the menu is there once it has one).
    void AddHelp(std::string label, std::function<void()> action);
    // Small things the studio remembers between runs, such as a guide that was
    // seen, kept in the layout's file ([Studio][Settings]); with no file, only
    // until the window closes. "" if never set.
    std::string Remembered(const std::string& key) const;
    void Remember(const std::string& key, const std::string& value);
    // A switch in the View menu, remembered as `key` ("on" or "off"); off until it is turned on.
    void AddSwitch(std::string label, std::string key, std::string tooltip);
    bool On(const std::string& key) const { return Remembered(key) == "on"; }
    void Set(const std::string& key, bool on) { Remember(key, on ? "on" : "off"); }

private:
    friend struct StudioSettings;   // reads and writes m_Remembered in the layout's file
    void Layout(unsigned int dock, float width, float height);

    std::vector<std::unique_ptr<EditorPanel>> m_Panels;
    std::vector<std::pair<std::string, std::function<void()>>> m_Help;
    struct Item {
        std::string label;
        std::function<void()> action;
        std::function<std::string()> whyNot;
    };
    std::vector<std::pair<std::string, std::vector<Item>>> m_Menus;   // in the order they were added
    struct Switch {
        std::string label, key, tooltip;
    };
    std::vector<Switch> m_Switches;
    std::map<std::string, std::string> m_Remembered;
    bool m_Handler = false;   // StudioSettings is registered with ImGui
    std::string m_Ini;
    bool m_Laid = false, m_Reset = false;
    std::vector<std::string> m_Focus;   // bring these tabs to the front on the next frame
};
