#include <gtest/gtest.h>

#include "lib/JsonParser/ReleaseVersion.h"

namespace {

using release_version::isNewer;

TEST(ReleaseVersion, VersionOfStripsTheTagPrefix) {
  EXPECT_STREQ(release_version::versionOf("crosspda-v0.1.0"), "0.1.0");
  EXPECT_STREQ(release_version::versionOf("v2.4.1"), "2.4.1");
  EXPECT_STREQ(release_version::versionOf("2.4.1"), "2.4.1");
  EXPECT_STREQ(release_version::versionOf("crosspda-0.1.0"), "crosspda-0.1.0");
}

TEST(ReleaseVersion, CrossPdaTagsCompareByTheirNumbers) {
  EXPECT_TRUE(isNewer("crosspda-v0.1.1", "0.1.0"));
  EXPECT_TRUE(isNewer("crosspda-v0.2.0", "0.1.9"));
  EXPECT_TRUE(isNewer("crosspda-v1.0.0", "0.9.9"));
  EXPECT_TRUE(isNewer("crosspda-v0.1.10", "0.1.9"));
  EXPECT_FALSE(isNewer("crosspda-v0.1.0", "0.1.0"));
  EXPECT_FALSE(isNewer("crosspda-v0.1.0", "0.1.1"));
  EXPECT_FALSE(isNewer("crosspda-v0.0.9", "0.1.0"));
}

TEST(ReleaseVersion, PlainTagsStillWork) {
  EXPECT_TRUE(isNewer("v2.4.1", "2.4.0"));
  EXPECT_TRUE(isNewer("2.4.1", "2.4.0"));
  EXPECT_FALSE(isNewer("v2.4.0", "2.4.0"));
  EXPECT_FALSE(isNewer("2.3.9", "2.4.0"));
}

TEST(ReleaseVersion, ACandidateBuildTakesTheSameRelease) {
  EXPECT_TRUE(isNewer("crosspda-v0.1.0", "0.1.0-rc+abc1234"));
  EXPECT_FALSE(isNewer("crosspda-v0.0.9", "0.1.0-rc+abc1234"));
}

TEST(ReleaseVersion, UnreadableVersionsAreNeverNewer) {
  EXPECT_FALSE(isNewer("", "0.1.0"));
  EXPECT_FALSE(isNewer("crosspda-vnext", "0.1.0"));
  EXPECT_FALSE(isNewer("crosspda-v1.2", "0.1.0"));
  EXPECT_FALSE(isNewer("crosspda-v9.0.0", "crosspda-0abc1234"));
  EXPECT_FALSE(isNewer("crosspda-v9.0.0", "main-abc1234"));
}

TEST(ReleaseVersion, AssetNameFollowsTheTag) {
  char name[48];
  ASSERT_TRUE(release_version::assetName("crosspda-v0.1.0", "-x4pro", name, sizeof(name)));
  EXPECT_STREQ(name, "crosspda-0.1.0-x4pro.bin");
  ASSERT_TRUE(release_version::assetName("2.4.1", "-x3-x4", name, sizeof(name)));
  EXPECT_STREQ(name, "crosspoint-2.4.1-x3-x4.bin");
}

}  // namespace
