#pragma once
// The map editor's forms: a new map, a new (or changed) prop or tile, a new
// person, and the game's title and menu. What they may save is decided by
// NewMaps, AssetRegistry, NpcEditor and GameEditor.
#include "MapViewerModel.hpp"
#include "SpriteImport.hpp"
#include "ViewerTexture.hpp"

#include <map>
#include <string>
#include <vector>

class MapForms {
public:
    enum class Done { NOTHING, MAP, ASSET, PERSON, PICTURES, GAME };

    void OpenNewMap(int tile);                        // `tile`: its floor to start with
    void OpenAsset(const MapViewerModel& model, const AssetForm& form);
    void OpenPerson(const MapViewerModel& model);
    void OpenGame(const MapViewerModel& model);   // game.json's title, and what the start menu has
    const std::string& Title() const { return m_Title; }   // as typed so far
    // The pictures form (phase 34): PNG files, dropped on the window or typed, become a person's
    // look (SpriteImport). `forPerson`: the New person form opens again after, wearing them.
    void OpenImport(const MapViewerModel& model, const std::vector<std::string>& files, bool forPerson = false);
    // Adds pictures to the open pictures form (a folder adds the PNGs in it), as a drop does.
    void AddPictures(const std::vector<std::string>& files);
    bool ImportOpen() const { return m_ImportShown || m_OpenImport; }
    const std::string& ImportedName() const { return m_Imported; }   // after Done::PICTURES
    // Draws the open form; says what was saved with it.
    Done Draw(MapViewerModel& model);
    const std::string& MapName() const { return m_Map.name; }   // after Done::MAP
    const AssetForm& Asset() const { return m_Asset; }          // after Done::ASSET
    const PersonForm& Person() const { return m_PersonForm; }   // after Done::PERSON: to be placed with a click
    void ForgetTextures();

private:
    Done DrawNewMap(MapViewerModel& model);
    Done DrawAsset(MapViewerModel& model);
    Done DrawPerson(MapViewerModel& model);
    Done DrawImport(MapViewerModel& model);
    Done DrawGame(MapViewerModel& model);
    void DrawPictures(MapViewerModel& model);
    void DrawPosition(MapViewerModel& model);

    bool m_OpenMap = false, m_OpenAsset = false, m_OpenPerson = false;   // open it on the next Draw
    PersonForm m_PersonForm;
    std::vector<std::string> m_Sprites;
    char m_Lines[1024] = "";
    NewMap m_Map;
    AssetForm m_Asset;
    char m_Name[64] = "", m_Search[64] = "";
    std::vector<AssetRegistry::ImageFile> m_Images;
    std::string m_Shown;             // the image in m_Picture
    ViewerTexture m_Picture, m_Person;
    float m_DragX = 0, m_DragY = 0;  // less than a pixel, so far
    // The title and menu form. What was changed in it is saved, and nothing else.
    bool m_OpenGame = false;
    GameEditor::Change m_Change;
    std::string m_Title;
    bool m_Bag = true, m_Money = true;
    // The pictures form.
    bool m_OpenImport = false, m_ImportShown = false, m_ImportForPerson = false, m_NameTyped = false;
    std::vector<SpriteImport::Pick> m_Picks;
    std::vector<std::string> m_Existing;            // the files in npcs/ when it opened
    char m_ImportName[64] = "", m_ImportPath[512] = "";
    std::string m_Imported;
    std::map<std::string, ViewerTexture> m_PickArt;   // by file
};
