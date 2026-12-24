#pragma once

#include <cstdio>
#include <cstring>

// Release tags and versions for the over-the-air updater. CrossPDA tags are
// "crosspda-vX.Y.Z"; plain "vX.Y.Z" and "X.Y.Z" are also read.
namespace release_version {

constexpr char kCrossPdaPrefix[] = "crosspda-v";

inline bool isCrossPdaTag(const char* tag) { return strncmp(tag, kCrossPdaPrefix, sizeof(kCrossPdaPrefix) - 1) == 0; }

// The version part of a tag: "crosspda-v1.2.3" and "v1.2.3" give "1.2.3".
inline const char* versionOf(const char* tag) {
  if (isCrossPdaTag(tag)) return tag + sizeof(kCrossPdaPrefix) - 1;
  if (tag[0] == 'v') return tag + 1;
  return tag;
}

// True when `version` starts with three dot-separated numbers.
inline bool parse(const char* version, int& major, int& minor, int& patch) {
  major = minor = patch = 0;
  return sscanf(version, "%d.%d.%d", &major, &minor, &patch) == 3;
}

// Whether the release `latestTag` is newer than this build's `currentVersion`.
// A tag or version without three numbers is never newer. On an "-rc" build the
// same X.Y.Z counts as newer, since the release follows its candidate.
inline bool isNewer(const char* latestTag, const char* currentVersion) {
  const char* latest = versionOf(latestTag);
  const char* current = versionOf(currentVersion);
  if (strcmp(latest, current) == 0) return false;
  int lMajor, lMinor, lPatch, cMajor, cMinor, cPatch;
  if (!parse(latest, lMajor, lMinor, lPatch) || !parse(current, cMajor, cMinor, cPatch)) return false;
  if (lMajor != cMajor) return lMajor > cMajor;
  if (lMinor != cMinor) return lMinor > cMinor;
  if (lPatch != cPatch) return lPatch > cPatch;
  return strstr(current, "-rc") != nullptr;
}

// The firmware file a release carries for this board: "crosspda-1.2.3-x4pro.bin"
// for CrossPDA tags, else the inherited "crosspoint-<tag><suffix>.bin".
// `suffix` includes its leading '-'. Returns false if `out` is too small.
inline bool assetName(const char* tag, const char* suffix, char* out, size_t outSize) {
  const int n = isCrossPdaTag(tag) ? snprintf(out, outSize, "crosspda-%s%s.bin", versionOf(tag), suffix)
                                   : snprintf(out, outSize, "crosspoint-%s%s.bin", tag, suffix);
  return n > 0 && static_cast<size_t>(n) < outSize;
}

}  // namespace release_version
