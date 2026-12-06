#include <gtest/gtest.h>

#include <type_traits>

#include "PimStore.h"

TEST(PimStore, Constructs) {
  pim::PimStore store;
  (void)store;
}

// One store owns the log file, so copies must not exist.
TEST(PimStore, IsNotCopyable) {
  EXPECT_FALSE(std::is_copy_constructible_v<pim::PimStore>);
  EXPECT_FALSE(std::is_copy_assignable_v<pim::PimStore>);
}
