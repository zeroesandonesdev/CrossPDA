#include <PimButtons.h>
#include <gtest/gtest.h>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

// Spec "Default button actions".
TEST(PimButtons, Defaults) {
  const NavigationSettings none;
  EXPECT_EQ(buttonAction(none, PimButton::Home, Press::Tap), ButtonAction::Launcher);
  EXPECT_EQ(buttonAction(none, PimButton::Home, Press::Hold), ButtonAction::Today);
  EXPECT_EQ(buttonAction(none, PimButton::Left, Press::Tap), ButtonAction::Previous);
  EXPECT_EQ(buttonAction(none, PimButton::Right, Press::Tap), ButtonAction::Next);
  EXPECT_EQ(buttonAction(none, PimButton::Left, Press::Hold), ButtonAction::None);
  EXPECT_EQ(buttonAction(none, PimButton::Right, Press::Hold), ButtonAction::None);
  EXPECT_EQ(buttonAction(none, PimButton::Home, Press::Double), ButtonAction::None);
}

// Spec "Remapping": Left hold to New note, then Calculator.
TEST(PimButtons, ChosenActionWins) {
  NavigationSettings settings;
  setButtonAction(settings, PimButton::Left, Press::Hold, ButtonAction::NewNote);
  EXPECT_EQ(buttonAction(settings, PimButton::Left, Press::Hold), ButtonAction::NewNote);
  setButtonAction(settings, PimButton::Left, Press::Hold, ButtonAction::Calculator);
  setButtonAction(settings, PimButton::Home, Press::Tap, ButtonAction::None);
  EXPECT_EQ(buttonAction(settings, PimButton::Left, Press::Hold), ButtonAction::Calculator);
  EXPECT_EQ(buttonAction(settings, PimButton::Home, Press::Tap), ButtonAction::None);
}

// Choosing the default stores nothing.
TEST(PimButtons, DefaultChoiceStoresNothing) {
  NavigationSettings settings;
  setButtonAction(settings, PimButton::Home, Press::Tap, ButtonAction::Launcher);
  setButtonAction(settings, PimButton::Home, Press::Hold, ButtonAction::Today);
  EXPECT_EQ(settings.actions[0][0], kButtonDefault);
  EXPECT_EQ(settings.actions[0][1], kButtonDefault);
  EXPECT_TRUE(encodeNavigation(settings).empty());
}

TEST(PimButtons, DecodeIgnoresBadValuesAndKeepsUnknownTags) {
  PVector<RawField> fields;
  RawField f;
  f.tag = 4;  // Left hold
  f.value.push_back(static_cast<uint8_t>(ButtonAction::Calculator));
  fields.push_back(f);
  f.tag = 5;  // Right tap, out of range
  f.value[0] = 24;
  fields.push_back(f);
  f.tag = 8;  // Home double tap
  f.value[0] = static_cast<uint8_t>(ButtonAction::RefreshScreen);
  fields.push_back(f);
  f.tag = 11;  // unknown (9 and 10 are the Launcher's apps)
  f.value[0] = 3;
  fields.push_back(f);
  const NavigationSettings decoded = decodeNavigation(fields);
  EXPECT_EQ(buttonAction(decoded, PimButton::Left, Press::Hold), ButtonAction::Calculator);
  EXPECT_EQ(buttonAction(decoded, PimButton::Right, Press::Tap), ButtonAction::Next);
  EXPECT_EQ(buttonAction(decoded, PimButton::Home, Press::Double), ButtonAction::RefreshScreen);
  ASSERT_EQ(decoded.unknown.size(), 1u);
  const PVector<RawField> out = encodeNavigation(decoded);
  ASSERT_EQ(out.size(), 3u);
  EXPECT_EQ(out[0].tag, 4);
  EXPECT_EQ(out[1].tag, 8);
  EXPECT_EQ(out[2].tag, 11);
}

// Design D40: an action a button no longer offers reads as its default;
// the stored value is kept.
TEST(PimButtons, DroppedActionsReadAsDefaults) {
  NavigationSettings settings;
  settings.actions[0][0] = static_cast<uint8_t>(ButtonAction::JumpToToday);  // Home tap
  settings.actions[1][1] = static_cast<uint8_t>(ButtonAction::Calendar);     // Left hold
  settings.actions[2][0] = static_cast<uint8_t>(ButtonAction::Search);       // Right tap
  settings.actions[0][1] = static_cast<uint8_t>(ButtonAction::Previous);     // Home hold: not in Home's list
  EXPECT_EQ(buttonAction(settings, PimButton::Home, Press::Tap), ButtonAction::Launcher);
  EXPECT_EQ(buttonAction(settings, PimButton::Left, Press::Hold), ButtonAction::None);
  EXPECT_EQ(buttonAction(settings, PimButton::Right, Press::Tap), ButtonAction::Next);
  EXPECT_EQ(buttonAction(settings, PimButton::Home, Press::Hold), ButtonAction::Today);
  EXPECT_EQ(settings.actions[1][1], static_cast<uint8_t>(ButtonAction::Calendar));
}

TEST(PimButtons, SideOnlyAndAgendaDropped) {
  NavigationSettings settings;
  settings.homeDoubleTap = static_cast<uint8_t>(ButtonAction::Calculator);  // side buttons only
  settings.actions[1][0] = static_cast<uint8_t>(ButtonAction::Today);       // Agenda on Left tap
  settings.actions[2][1] = static_cast<uint8_t>(ButtonAction::Today);       // Agenda on Right hold
  settings.actions[1][1] = static_cast<uint8_t>(ButtonAction::QuickNote);   // dropped by the owner
  EXPECT_EQ(buttonAction(settings, PimButton::Home, Press::Double), ButtonAction::None);
  EXPECT_EQ(buttonAction(settings, PimButton::Left, Press::Tap), ButtonAction::Previous);
  EXPECT_EQ(buttonAction(settings, PimButton::Right, Press::Hold), ButtonAction::None);
  EXPECT_EQ(buttonAction(settings, PimButton::Left, Press::Hold), ButtonAction::None);
}

// No frontlight: Toggle frontlight leaves every list and a stored one is dropped.
TEST(PimButtons, NoFrontlight) {
  NavigationSettings settings;
  settings.actions[0][0] = static_cast<uint8_t>(ButtonAction::ToggleFrontlight);  // Home tap
  settings.actions[2][1] = static_cast<uint8_t>(ButtonAction::ToggleFrontlight);  // Right hold
  setFrontlightPresent(false);
  ButtonAction choices[kMaxButtonChoices];
  const size_t home = buttonChoices(PimButton::Home, Press::Tap, choices);
  const size_t side = buttonChoices(PimButton::Left, Press::Hold, choices);
  const bool homeOffers = buttonOffers(PimButton::Home, Press::Double, ButtonAction::ToggleFrontlight);
  const ButtonAction homeTap = buttonAction(settings, PimButton::Home, Press::Tap);
  const ButtonAction rightHold = buttonAction(settings, PimButton::Right, Press::Hold);
  setFrontlightPresent(true);
  EXPECT_EQ(home, 6u);
  EXPECT_EQ(side, 14u);
  EXPECT_FALSE(homeOffers);
  EXPECT_EQ(homeTap, ButtonAction::Launcher);
  EXPECT_EQ(rightHold, ButtonAction::None);
  EXPECT_EQ(buttonAction(settings, PimButton::Home, Press::Tap), ButtonAction::ToggleFrontlight);
}

// Saving skips unchanged settings, so Home double tap alone must count.
TEST(PimButtons, SameButtonSettingsSeesEveryField) {
  NavigationSettings a;
  NavigationSettings b;
  EXPECT_TRUE(sameButtonSettings(a, b));
  b.homeDoubleTap = static_cast<uint8_t>(ButtonAction::RefreshScreen);
  EXPECT_FALSE(sameButtonSettings(a, b));
  b = NavigationSettings{};
  b.actions[2][1] = static_cast<uint8_t>(ButtonAction::Weather);
  EXPECT_FALSE(sameButtonSettings(a, b));
}

// The owner's lists (D40), in menu order.
TEST(PimButtons, Lists) {
  ButtonAction choices[kMaxButtonChoices];
  ASSERT_EQ(buttonChoices(PimButton::Home, Press::Tap, choices), 7u);
  EXPECT_EQ(choices[0], ButtonAction::Launcher);
  EXPECT_EQ(choices[1], ButtonAction::Today);
  EXPECT_EQ(choices[5], ButtonAction::ContinueReading);
  EXPECT_EQ(choices[6], ButtonAction::None);
  EXPECT_EQ(buttonChoices(PimButton::Home, Press::Double, choices), 7u);
  ASSERT_EQ(buttonChoices(PimButton::Left, Press::Hold, choices), 15u);
  EXPECT_EQ(choices[5], ButtonAction::Previous);
  EXPECT_EQ(choices[8], ButtonAction::NewNote);
  EXPECT_EQ(choices[11], ButtonAction::Calculator);
  EXPECT_EQ(choices[12], ButtonAction::Weather);
  EXPECT_EQ(choices[13], ButtonAction::Sync);  // hub-sync 7.2
  EXPECT_EQ(choices[14], ButtonAction::None);
  EXPECT_FALSE(buttonOffers(PimButton::Home, Press::Tap, ButtonAction::Sync));
  EXPECT_FALSE(buttonOffers(PimButton::Left, Press::Tap, ButtonAction::QuickNote));
  EXPECT_EQ(buttonChoices(PimButton::Left, Press::Double, choices), 0u);
  EXPECT_FALSE(buttonOffers(PimButton::Home, Press::Tap, ButtonAction::NewTask));
  EXPECT_TRUE(buttonOffers(PimButton::Right, Press::Tap, ButtonAction::NewTask));
}

// Spec "Double tap": Home double tap set to Toggle frontlight persists; Left
// has no double tap.
TEST(PimButtons, HomeDoubleTap) {
  NavigationSettings settings;
  setButtonAction(settings, PimButton::Home, Press::Double, ButtonAction::ToggleFrontlight);
  setButtonAction(settings, PimButton::Left, Press::Double, ButtonAction::Launcher);
  EXPECT_EQ(buttonAction(settings, PimButton::Home, Press::Double), ButtonAction::ToggleFrontlight);
  EXPECT_EQ(buttonAction(settings, PimButton::Left, Press::Double), ButtonAction::None);
  EXPECT_EQ(buttonAction(decodeNavigation(encodeNavigation(settings)), PimButton::Home, Press::Double),
            ButtonAction::ToggleFrontlight);
  setButtonAction(settings, PimButton::Home, Press::Double, ButtonAction::None);  // the default
  EXPECT_TRUE(encodeNavigation(settings).empty());
}

// Spec "Remapping": mappings persist.
TEST(PimButtons, SavedButtonsSurviveRestart) {
  store_test::Device device;
  {
    store_test::Device::Session s(device);
    PimSettings settings = loadSettings(s.store);
    setButtonAction(settings.navigation, PimButton::Right, Press::Hold, ButtonAction::ContinueReading);
    ASSERT_TRUE(saveNavigation(s.store, settings.navigation));
  }
  store_test::Device::Session s(device);
  const PimSettings loaded = loadSettings(s.store);
  EXPECT_EQ(buttonAction(loaded.navigation, PimButton::Right, Press::Hold), ButtonAction::ContinueReading);
  EXPECT_EQ(buttonAction(loaded.navigation, PimButton::Home, Press::Tap), ButtonAction::Launcher);
}
