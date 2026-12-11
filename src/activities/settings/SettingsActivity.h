#pragma once
#include <I18n.h>
#include <VectorFontSupport.h>

#include <functional>
#include <span>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "SettingsSection.h"
#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

enum class SettingType { TOGGLE, ENUM, ACTION, VALUE, STRING };

enum class SettingAction {
  None,
  RemapFrontButtons,
  CustomiseStatusBar,
  ClockSettings,
  KOReaderSync,
  OPDSBrowser,
  Network,
  Bluetooth,
  ClearCache,
  RefreshLibrary,
  CheckForUpdates,
  SdFirmwareUpdate,
  Language,
  DownloadFonts,
  TextSettings,
  Plugins,
  KeyboardLayouts,
  UiFont,
  HomeButton,
  ControlsPower,
  ControlsFront,
  ControlsSide,
  ControlsTouch,
  About,
};

struct SettingInfo {
  StrId nameId;
  SettingType type;
  uint8_t CrossPointSettings::* valuePtr = nullptr;
  std::vector<StrId> enumValues;
  std::span<const StrId> staticEnumValues;
  std::vector<std::string> enumStringValues;  // runtime alternative to StrId enumValues (for SD card fonts etc.)
  SettingAction action = SettingAction::None;

  struct ValueRange {
    uint8_t min;
    uint8_t max;
    uint8_t step;
  };
  ValueRange valueRange = {};

  const char* key = nullptr;             // JSON API key (nullptr for ACTION types)
  StrId category = StrId::STR_NONE_OPT;  // Category for web UI grouping
  bool obfuscated = false;               // Save/load via base64 obfuscation (passwords)
  bool inTextSettings = false;           // Surfaced in the Text Settings screen; hidden from the flat Reader list

  bool webHidden = false;  // Persisted normally, but omitted from the generic Web Settings API

  // Direct char[] string fields (for settings stored in CrossPointSettings)
  size_t stringOffset = 0;
  size_t stringMaxLen = 0;

  // Dynamic accessors (for settings stored outside CrossPointSettings, e.g. KOReaderCredentialStore)
  std::function<uint8_t()> valueGetter;
  std::function<void(uint8_t)> valueSetter;
  std::function<std::string()> stringGetter;
  std::function<void(const std::string&)> stringSetter;

  SettingInfo& withObfuscated() {
    obfuscated = true;
    return *this;
  }

  SettingInfo& withTextSettings() {
    inTextSettings = true;
    return *this;
  }

  SettingInfo& withWebHidden() {
    webHidden = true;
    return *this;
  }

  std::span<const StrId> enumLabels() const {
    return staticEnumValues.empty() ? std::span<const StrId>(enumValues) : staticEnumValues;
  }

  static SettingInfo Toggle(StrId nameId, uint8_t CrossPointSettings::* ptr, const char* key = nullptr,
                            StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::TOGGLE;
    s.valuePtr = ptr;
    s.key = key;
    s.category = category;
    return s;
  }

  static SettingInfo Enum(StrId nameId, uint8_t CrossPointSettings::* ptr, std::vector<StrId> values,
                          const char* key = nullptr, StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::ENUM;
    s.valuePtr = ptr;
    s.enumValues = std::move(values);
    s.key = key;
    s.category = category;
    return s;
  }

  static SettingInfo StaticEnum(StrId nameId, uint8_t CrossPointSettings::* ptr, std::span<const StrId> values,
                                const char* key = nullptr, StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::ENUM;
    s.valuePtr = ptr;
    s.staticEnumValues = values;
    s.key = key;
    s.category = category;
    return s;
  }

  static SettingInfo Action(StrId nameId, SettingAction action) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::ACTION;
    s.action = action;
    return s;
  }

  static SettingInfo Value(StrId nameId, uint8_t CrossPointSettings::* ptr, const ValueRange valueRange,
                           const char* key = nullptr, StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::VALUE;
    s.valuePtr = ptr;
    s.valueRange = valueRange;
    s.key = key;
    s.category = category;
    return s;
  }

  static SettingInfo String(StrId nameId, const char* ptr, size_t maxLen, const char* key = nullptr,
                            StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::STRING;
    s.stringOffset = (size_t)ptr - (size_t)&SETTINGS;
    s.stringMaxLen = maxLen;
    s.key = key;
    s.category = category;
    return s;
  }

  static SettingInfo DynamicEnum(StrId nameId, std::vector<StrId> values, std::function<uint8_t()> getter,
                                 std::function<void(uint8_t)> setter, const char* key = nullptr,
                                 StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::ENUM;
    s.enumValues = std::move(values);
    s.valueGetter = std::move(getter);
    s.valueSetter = std::move(setter);
    s.key = key;
    s.category = category;
    return s;
  }

  static SettingInfo DynamicString(StrId nameId, std::function<std::string()> getter,
                                   std::function<void(const std::string&)> setter, const char* key = nullptr,
                                   StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::STRING;
    s.stringGetter = std::move(getter);
    s.stringSetter = std::move(setter);
    s.key = key;
    s.category = category;
    return s;
  }
};

enum class ControlsGroup : uint8_t { Root, Power, Front, Side, Touch };

// The rows of one SettingsSection and what activating one does: toggle or
// cycle it, open its option popup, or launch its sub-screen. Shared by
// SettingsActivity and, in CrossPDA, the organiser's Settings (D37).
class SettingsRows {
 public:
  // The screen that shows the rows.
  class Host {
   public:
    virtual void startSettingsChild(std::unique_ptr<Activity>&& activity, ActivityResultHandler resultHandler) = 0;
    virtual void openControlsGroup(ControlsGroup group) = 0;
    virtual void settingsRowsRebuilt() = 0;   // the row list changed
    virtual void settingsNeedRedraw() = 0;    // requestUpdate()
    virtual void settingsThemeChanged() = 0;  // re-derive the UI tokens

   protected:
    ~Host() = default;
  };

  SettingsRows(GfxRenderer& renderer, MappedInputManager& mappedInput, OptionPopup& optionPopup, Host& host,
               SettingsSection section, ControlsGroup controlsGroup);

  void onEnter();
  void rebuildSettings();
  void activate(int index);
  const std::vector<SettingInfo>& rows() const { return settings; }
  const char* title() const;
  static std::string settingValueText(const SettingInfo& setting);
  // A checkbox row: a toggle, or an Off/On enum.
  static bool isCheckbox(const SettingInfo& setting) {
    const auto labels = setting.enumLabels();
    const bool checkbox = setting.type == SettingType::TOGGLE ||
                          (setting.type == SettingType::ENUM && setting.enumStringValues.empty() &&
                           labels.size() == 2 && labels[0] == StrId::STR_STATE_OFF && labels[1] == StrId::STR_STATE_ON);
    return checkbox && (setting.valuePtr || setting.valueGetter);
  }
  static bool isChecked(const SettingInfo& setting) {
    return setting.valuePtr ? SETTINGS.*(setting.valuePtr) != 0 : setting.valueGetter() != 0;
  }
  // Set when a UI font failed to load under the open popup.
  bool redrawFontPopupBackground = false;

 private:
  GfxRenderer& renderer;
  MappedInputManager& mappedInput;
  OptionPopup& optionPopup;
  Host& host;
  const SettingsSection section;
  const ControlsGroup controlsGroup;
  std::vector<SettingInfo> settings;

  bool preserveQuickResumeTimeoutOn = false;
  bool quickResumeTimeoutAutoEnabled = false;

  void startActivityForResult(std::unique_ptr<Activity>&& activity, ActivityResultHandler resultHandler) {
    host.startSettingsChild(std::move(activity), std::move(resultHandler));
  }
  void requestUpdate() { host.settingsNeedRedraw(); }
  void resetUi() { host.settingsThemeChanged(); }
  void applyUiSettingChange(uint8_t CrossPointSettings::* valuePtr);
  void syncQuickResumeTimeoutForSleepScreen(bool sleepScreenChanged, bool quickResumeTimeoutChanged);
  void openSleepTimeoutPicker();
};

// The rows of one SettingsSection in CrossPoint's list.
class SettingsActivity final : public UiListActivity, private SettingsRows::Host {
  OptionPopup optionPopup;
  SettingsRows rows_;

  // Row structure (label/actionValue), rebuilt only when the setting list
  // changes; rowValues_ holds the live value text, refreshed every
  // buildScreen() by assigning into the existing strings.
  std::vector<std::string> rowValues_;
  std::vector<freeink::ui::ListItem> rowItems_;

  void rebuildRowItems();

  void startSettingsChild(std::unique_ptr<Activity>&& activity, ActivityResultHandler resultHandler) override {
    startActivityForResult(std::move(activity), std::move(resultHandler));
  }
  void openControlsGroup(ControlsGroup group) override;
  void settingsRowsRebuilt() override { rebuildRowItems(); }
  void settingsNeedRedraw() override { requestUpdate(); }
  void settingsThemeChanged() override { resetUi(); }

  int listCount() const override { return static_cast<int>(rows_.rows().size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  const char* headerTitle() const override { return rows_.title(); }
  void drawFooter() override;

 public:
  SettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, SettingsSection section,
                   ControlsGroup controlsGroup = ControlsGroup::Root);
  void onEnter() override;
  void render(RenderLock&& lock) override;
};
