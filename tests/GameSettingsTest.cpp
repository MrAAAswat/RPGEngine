// Settings without an audio device (tests never open one, like CI machines).
#include "GameSettings.hpp"
#include "TestHelpers.hpp"

TEST(GameSettingsTest, VolumeChangesWithoutAudioDontTouchTheMixer) {
    ASSERT_FALSE(GameSettings::AudioIsOpen());
    GameSettings::SetVolume(150);   // used to call Mix_Volume on a closed mixer
    EXPECT_EQ(GameSettings::GetVolume(), 100);
    GameSettings::SetVolume(30);
    EXPECT_EQ(GameSettings::GetVolume(), 30);
}

TEST(GameSettingsTest, DisplayDefaultsAndRoundTrip) {
    const DisplaySettings defaults;
    EXPECT_FALSE(defaults.fullscreen);
    EXPECT_TRUE(defaults.vsync);
    EXPECT_EQ(defaults.scale, ScaleMode::FIT);
    EXPECT_EQ(defaults.width, 0);   // as large as fits
    std::vector<std::string> errors;
    EXPECT_EQ(DisplaySettings::FromJson(nlohmann::json::object(), errors), defaults);   // an old settings.json
    EXPECT_TRUE(errors.empty());

    // Through settings.json (the tests' own user folder), without an audio device.
    DisplaySettings changed;
    changed.fullscreen = true;
    changed.vsync = false;
    changed.scale = ScaleMode::INTEGER;
    changed.width = 1920;
    changed.height = 1080;
    int told = 0;
    GameSettings::SetDisplayHook([&](const DisplaySettings& d) {
        ++told;
        EXPECT_EQ(d, changed);
    });
    GameSettings::SetDisplay(changed);
    EXPECT_EQ(told, 1);
    GameSettings::SetDisplayHook(nullptr);
    GameSettings::Save();
    GameSettings::SetDisplay(defaults);
    GameSettings::Load();
    EXPECT_EQ(GameSettings::Display(), changed);
    EXPECT_EQ(changed.ToJson().dump(), R"({"fullscreen":true,"height":1080,"scale":"integer","vsync":false,"width":1920})");
    GameSettings::SetDisplay(defaults);
    GameSettings::Save();
}

TEST(GameSettingsTest, DisplayErrorsNameTheField) {
    std::vector<std::string> errors;
    const DisplaySettings d = DisplaySettings::FromJson(
        {{"fullscreen", "yes"}, {"scale", "stretch"}, {"width", 1920}, {"height", 0}, {"vsync", false}}, errors);
    EXPECT_EQ(errors, (std::vector<std::string>{
                          "settings.json: display.fullscreen: should be true or false",
                          "settings.json: display.scale: should be \"fit\" or \"integer\"",
                          "settings.json: display.height: is 0 while the other isn't; both 0 means as large as fits"}));
    EXPECT_FALSE(d.fullscreen);   // the wrong ones keep their defaults, the right one is read
    EXPECT_FALSE(d.vsync);
    EXPECT_EQ(d.width, 0);
    errors.clear();
    DisplaySettings::FromJson({{"width", -5}, {"height", 100}}, errors);
    EXPECT_EQ(errors.size(), 1u);
    EXPECT_NE(errors[0].find("display.width"), std::string::npos);
}
