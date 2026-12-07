#pragma once

#if CROSSPDA_PIM

#include <PimDevice.h>
#include <PimSdFileSystem.h>
#include <PimStore.h>

// Owns the one organiser store. Use it from the main loop task only.
class PimService {
 public:
  static PimService& getInstance() {
    static PimService instance;
    return instance;
  }
  PimService(const PimService&) = delete;
  PimService& operator=(const PimService&) = delete;

  // Called once from loop() after the first frame: opens the store, makes sure
  // the default notebook exists and writes a backup when one is due. Times go
  // to the serial log.
  void begin();
  // Before a firmware install (spec firmware-updates): writes a backup.
  // Returns nullptr to go ahead, or the message to show when the install must
  // stop (backup failed, or clock not set). A store that isn't open or isn't
  // writable is skipped and the install proceeds, so an update can still fix it.
  const char* backupBeforeUpdate();
  bool isOpen() const { return opened; }
  // Check isOpen() first, and writable() before offering edits.
  pim::PimStore& store() { return pimStore; }

 private:
  PimService() : pimStore(fs, clock, random) {}
  void backupIfDue();
  // Local date (YYYYMMDD) and seconds since midnight; false until the clock is trusted.
  bool localNow(uint32_t& date, uint32_t& seconds);

  // Declared before pimStore, which keeps references to them.
  pim::SdFileSystem fs;
  pim::TrustedWallClock clock;
  pim::EspRandomSource random;
  pim::PimStore pimStore;
  bool opened = false;
};

#define PIM_SERVICE PimService::getInstance()

#endif  // CROSSPDA_PIM
