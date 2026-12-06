#pragma once

namespace pim {

// The CrossPDA organiser store (openspec/changes/core-data-model).
class PimStore {
 public:
  PimStore() = default;
  PimStore(const PimStore&) = delete;
  PimStore& operator=(const PimStore&) = delete;
};

}  // namespace pim
