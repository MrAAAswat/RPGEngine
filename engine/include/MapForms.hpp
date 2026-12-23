#pragma once
// The map editor's forms: a new map, a new (or changed) prop or tile, and a new
// person. What they may save is decided by NewMaps, AssetRegistry and NpcEditor.
#include "MapViewerModel.hpp"
#include "ViewerTexture.hpp"

#include <string>
#include <vector>

class MapForms {
public:
    enum class Done { NOTHING, MAP, ASSET, PERSON };

    void OpenNewMap(int tile);                        // `tile`: its floor to start with
    void OpenAsset(const MapViewerModel& model, const AssetForm& form);
    void OpenPerson(const MapViewerModel& model);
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
};
