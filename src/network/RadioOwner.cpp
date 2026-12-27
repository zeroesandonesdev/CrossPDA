#if CROSSPDA_PIM
#include "RadioOwner.h"

#include <mutex>

namespace radio_owner {
namespace {
std::mutex guard;
uint8_t owners = 0;
bool jobJoined = false;  // a job joined the radio and nobody has turned it off since
}  // namespace

void take(const Owner who, const bool alreadyJoined) {
  const std::lock_guard<std::mutex> lock(guard);
  owners |= who;
  if (!alreadyJoined) jobJoined = true;
}

bool release(const Owner who, const bool mayTurnOff) {
  const std::lock_guard<std::mutex> lock(guard);
  owners &= static_cast<uint8_t>(~who);
  if (owners != 0 || !jobJoined || !mayTurnOff) return false;
  jobJoined = false;
  return true;
}

void screenTakes() {
  const std::lock_guard<std::mutex> lock(guard);
  jobJoined = false;
}

}  // namespace radio_owner

#endif  // CROSSPDA_PIM
