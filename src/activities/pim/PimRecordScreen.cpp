#if CROSSPDA_PIM

#include "PimRecordScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <PimTrash.h>

#include <cstdio>

#include "PimNavigation.h"
#include "PimService.h"

PimRecordScreen::PimRecordScreen(std::string name, GfxRenderer& renderer, MappedInputManager& mappedInput,
                                 const pim::ui::AppSlot app, const pim::RecordId& item)
    : PimScreen(std::move(name), renderer, mappedInput, app), item(item) {}

const char* PimRecordScreen::actionLabel(const uint8_t index) const {
  switch (index) {
    case kNew:
      return tr(STR_PIM_NEW);
    case kEdit:
      return tr(STR_PIM_EDIT);
    case kLink:
      return tr(STR_PIM_LINK);
    default:
      return tr(STR_DETAILS);
  }
}

bool PimRecordScreen::actionEnabled(const uint8_t index) const { return found && index != kLink; }

void PimRecordScreen::onAction(const uint8_t index) {
  if (!found) return;
  switch (index) {
    case kNew:
      onNew();
      return;
    case kEdit:
      onEdit();
      return;
    case kDetails: {
      const char* options[] = {tr(STR_DELETE)};
      showOptions(tr(STR_DETAILS), options, 1, 0, [this](const int choice) {
        if (choice == 0) confirmDelete();
      });
      return;
    }
    default:
      return;
  }
}

namespace {

// One whole sentence per role and count, so translators can agree the words.
StrId linkSentence(const uint8_t role, const bool many) {
  switch (role) {
    case pim::kRoleTask:
      return many ? StrId::STR_PIM_DELETE_LINKS_TASKS : StrId::STR_PIM_DELETE_LINKS_TASK;
    case pim::kRoleEvent:
      return many ? StrId::STR_PIM_DELETE_LINKS_EVENTS : StrId::STR_PIM_DELETE_LINKS_EVENT;
    case pim::kRoleContact:
      return many ? StrId::STR_PIM_DELETE_LINKS_CONTACTS : StrId::STR_PIM_DELETE_LINKS_CONTACT;
    case pim::kRoleNote:
      return many ? StrId::STR_PIM_DELETE_LINKS_NOTES : StrId::STR_PIM_DELETE_LINKS_NOTE;
    default:
      return many ? StrId::STR_PIM_DELETE_LINKS_ITEMS : StrId::STR_PIM_DELETE_LINKS_ITEM;
  }
}

}  // namespace

void PimRecordScreen::confirmDelete() {
  const pim::RecordId id = item;
  if (!PIM_SERVICE.isOpen()) return;
  pim::PimStore& store = PIM_SERVICE.store();
  const pim::ItemSummary* summary = store.summary(id);
  if (!summary) return;
  // Spec pim-item-screens "Deleting asks for confirmation and names the effect"
  // and "Trash screen". The title is shortened so both sentences fit the popup.
  char title[48];
  pim::ui::shortTitle(summary->title.empty() ? tr(STR_PIM_UNTITLED) : summary->title.c_str(), title, sizeof(title), 40);
  char message[320];
  int n = snprintf(message, sizeof(message), tr(STR_PIM_DELETE_TRASH_FORMAT), title);
  const pim::ui::DeleteEffect effect = pim::ui::deleteEffect(store, id);
  if (effect.linked > 0 && n >= 0 && static_cast<size_t>(n) < sizeof(message)) {
    snprintf(message + n, sizeof(message) - n, " ");
    ++n;
    snprintf(message + n, sizeof(message) - n, I18N.get(linkSentence(effect.role, effect.linked > 1)),
             static_cast<unsigned>(effect.linked));
  }
  confirmAction(tr(STR_DELETE), message, tr(STR_DELETE), [this, id] {
    if (!PIM_SERVICE.store().trashItem(id)) {
      LOG_ERR("PIM", "Not moved to Trash");
      return;
    }
    if (!PimNavigation::back(renderer, mappedInput)) PimNavigation::openApp(renderer, mappedInput, appSlot());
  });
}


#endif  // CROSSPDA_PIM
