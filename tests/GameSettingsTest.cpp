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
