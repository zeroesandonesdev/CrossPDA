#include "PimSyncJobLogic.h"

#include <cstring>

#include "PimPairing.h"

namespace pim {
namespace sync {

Refusal checkGuards(const GuardInputs& in) {
  if (!in.storeWritable) return Refusal::NotOpen;
  if (!in.pairing && in.pairings == 0) return Refusal::NotPaired;
  if (in.jobRunning || in.weatherBusy || in.newsBusy) return Refusal::Busy;
  // Not joined but the radio is on, or a hotspot even when joined: another
  // screen owns Wi-Fi.
  const bool hotspot = in.radio == RadioMode::AccessPoint || in.radio == RadioMode::Both;
  if (hotspot || (!in.wifiJoined && in.radio != RadioMode::Off)) return Refusal::RadioInUse;
  if (in.battery >= 0 && in.battery < kMinBattery) return Refusal::LowBattery;
  if (!in.wifiJoined && in.savedNetworks == 0) return Refusal::NoWifi;
  if (in.freeHeap < kMinStartFreeHeap || in.largestBlock < kMinStartBlock) return Refusal::NoMemory;
  return Refusal::None;
}

int matchReply(const DiscoveryReply& reply, const PVector<Pairing>& pairings, const uint8_t nonce[16]) {
  if (reply.kind != Looking::PairedHub || reply.protocol != kProtocolVersion) return -1;
  for (size_t i = 0; i < pairings.size(); ++i) {
    uint8_t tag[8];
    if (!discoveryTag(pairings[i].key, nonce, tag)) continue;
    for (uint8_t t = 0; t < reply.tagCount; ++t) {
      if (sameBytes(tag, reply.tags + t * 8, 8)) return static_cast<int>(i);
    }
  }
  return -1;
}

bool splitAddress(const char* text, char* host, const size_t hostSize, uint16_t& port, const uint16_t defaultPort) {
  if (text == nullptr || hostSize == 0) return false;
  while (*text == ' ') ++text;
  size_t len = std::strlen(text);
  while (len > 0 && text[len - 1] == ' ') --len;
  const char* colon = static_cast<const char*>(std::memchr(text, ':', len));
  const size_t hostLen = colon ? static_cast<size_t>(colon - text) : len;
  if (hostLen == 0 || hostLen >= hostSize) return false;
  port = defaultPort;
  if (colon) {
    const char* p = colon + 1;
    const char* end = text + len;
    if (p == end) return false;
    uint32_t value = 0;
    for (; p < end; ++p) {
      if (*p < '0' || *p > '9') return false;
      value = value * 10 + static_cast<uint32_t>(*p - '0');
      if (value > 65535) return false;
    }
    if (value == 0) return false;
    port = static_cast<uint16_t>(value);
  }
  // An IPv4 literal only: a name lookup can't be cut short by a cancel.
  uint32_t part = 0;
  int digits = 0;
  int dots = 0;
  for (size_t i = 0; i < hostLen; ++i) {
    if (text[i] == '.') {
      if (digits == 0 || ++dots > 3) return false;
      part = 0;
      digits = 0;
    } else if (text[i] >= '0' && text[i] <= '9' && digits < 3) {
      part = part * 10 + static_cast<uint32_t>(text[i] - '0');
      if (part > 255) return false;
      ++digits;
    } else {
      return false;
    }
  }
  if (dots != 3 || digits == 0) return false;
  std::memcpy(host, text, hostLen);
  host[hostLen] = '\0';
  return true;
}

AfterWait afterWait(const WaitResult& result) {
  // Go never comes here: the session follows on the same connection.
  return result.outcome == WaitResult::Outcome::Lost ? AfterWait::RetryLater : AfterWait::End;
}

AfterWait afterWaitSession(const SyncResult& result) {
  using Outcome = SyncResult::Outcome;
  if (result.outcome == Outcome::Done || result.outcome == Outcome::Lost) return AfterWait::WaitAgain;
  if (result.outcome == Outcome::HubRefused && result.code == AbortCode::Busy) return AfterWait::WaitAgain;
  return AfterWait::End;  // cancelled, or a refusal the user must see
}

}  // namespace sync
}  // namespace pim
