#include <PimButtons.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

// Spec "Default button actions".
TEST(PimButtons, Defaults) {
  const NavigationSettings none;
  EXPECT_EQ(buttonAction(none, HomeScreen::Today, PimButton::Home, Press::Tap), ButtonAction::Today);
  EXPECT_EQ(buttonAction(none, HomeScreen::Today, PimButton::Home, Press::Hold), ButtonAction::Launcher);
  EXPECT_EQ(buttonAction(none, HomeScreen::Launcher, PimButton::Home, Press::Tap), ButtonAction::Launcher);
  EXPECT_EQ(buttonAction(none, HomeScreen::Launcher, PimButton::Home, Press::Hold), ButtonAction::Today);
  EXPECT_EQ(buttonAction(none, HomeScreen::Today, PimButton::Left, Press::Tap), ButtonAction::Previous);
  EXPECT_EQ(buttonAction(none, HomeScreen::Today, PimButton::Right, Press::Tap), ButtonAction::Next);
  EXPECT_EQ(buttonAction(none, HomeScreen::Today, PimButton::Left, Press::Hold), ButtonAction::None);
  EXPECT_EQ(buttonAction(none, HomeScreen::Today, PimButton::Right, Press::Hold), ButtonAction::None);
}

// Spec "Remapping": Left-hold to Quick note.
TEST(PimButtons, ChosenActionWins) {
  NavigationSettings settings;
  setButtonAction(settings, HomeScreen::Today, PimButton::Left, Press::Hold, ButtonAction::QuickNote);
  setButtonAction(settings, HomeScreen::Today, PimButton::Home, Press::Tap, ButtonAction::None);
  EXPECT_EQ(buttonAction(settings, HomeScreen::Today, PimButton::Left, Press::Hold), ButtonAction::QuickNote);
  EXPECT_EQ(buttonAction(settings, HomeScreen::Launcher, PimButton::Home, Press::Tap), ButtonAction::None);
}

// Choosing the default stores nothing, so Home keeps following the home screen.
TEST(PimButtons, DefaultChoiceFollowsHomeScreen) {
  NavigationSettings settings;
  setButtonAction(settings, HomeScreen::Today, PimButton::Home, Press::Tap, ButtonAction::Today);
  EXPECT_EQ(settings.actions[0][0], kButtonDefault);
  EXPECT_EQ(buttonAction(settings, HomeScreen::Launcher, PimButton::Home, Press::Tap), ButtonAction::Launcher);
  EXPECT_TRUE(encodeNavigation(settings).empty());
}

TEST(PimButtons, DecodeIgnoresBadValuesAndKeepsUnknownTags) {
  PVector<RawField> fields;
  RawField f;
  f.tag = 4;  // Left hold
  f.value.push_back(static_cast<uint8_t>(ButtonAction::Search));
  fields.push_back(f);
  f.tag = 5;  // Right tap, out of range
  f.value[0] = 15;
  fields.push_back(f);
  f.tag = 9;  // unknown
  f.value[0] = 3;
  fields.push_back(f);
  const NavigationSettings decoded = decodeNavigation(fields);
  EXPECT_EQ(buttonAction(decoded, HomeScreen::Today, PimButton::Left, Press::Hold), ButtonAction::Search);
  EXPECT_EQ(buttonAction(decoded, HomeScreen::Today, PimButton::Right, Press::Tap), ButtonAction::Next);
  ASSERT_EQ(decoded.unknown.size(), 1u);
  const PVector<RawField> out = encodeNavigation(decoded);
  ASSERT_EQ(out.size(), 2u);
  EXPECT_EQ(out[0].tag, 4);
  EXPECT_EQ(out[1].tag, 9);
}

// Spec "Remapping": mappings persist.
TEST(PimButtons, SavedButtonsSurviveRestart) {
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    PimSettings settings = loadSettings(s.store);
    setButtonAction(settings.navigation, settings.home.home, PimButton::Right, Press::Hold,
                    ButtonAction::ContinueReading);
    ASSERT_TRUE(saveNavigation(s.store, settings.navigation));
  }
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_EQ(buttonAction(loaded.navigation, loaded.home.home, PimButton::Right, Press::Hold),
            ButtonAction::ContinueReading);
  EXPECT_EQ(buttonAction(loaded.navigation, loaded.home.home, PimButton::Home, Press::Tap), ButtonAction::Today);
}
