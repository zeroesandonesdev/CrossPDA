#pragma once

#include <PimMemory.h>

#include <cstddef>
#include <cstring>
#include <type_traits>

namespace news {

// A growable array of plain values whose memory comes from psramTryAlloc,
// so running out of PSRAM is a false return, never an abort.
template <typename T>
class TryBuf {
  static_assert(std::is_trivially_copyable<T>::value, "TryBuf holds plain values");

 public:
  TryBuf() = default;
  ~TryBuf() { pim::psramFree(items); }
  TryBuf(const TryBuf&) = delete;
  TryBuf& operator=(const TryBuf&) = delete;

  bool reserve(size_t n) {
    if (n <= capacity) return true;
    T* p = static_cast<T*>(pim::psramTryAlloc(n * sizeof(T)));
    if (p == nullptr) return false;
    if (count) std::memcpy(p, items, count * sizeof(T));
    pim::psramFree(items);
    items = p;
    capacity = n;
    return true;
  }
  bool push(const T& v) {
    if (count == capacity && !reserve(capacity ? capacity * 2 : 64)) return false;
    items[count++] = v;
    return true;
  }
  // For char buffers: appends `n` values.
  bool append(const T* v, size_t n) {
    if (count + n > capacity && !reserve(count + n > capacity * 2 ? count + n : capacity * 2)) return false;
    if (n) std::memcpy(items + count, v, n * sizeof(T));
    count += n;
    return true;
  }
  void clear() { count = 0; }
  void shrink(size_t n) { count = n; }
  void release() {
    pim::psramFree(items);
    items = nullptr;
    count = capacity = 0;
  }
  T& operator[](size_t i) { return items[i]; }
  const T& operator[](size_t i) const { return items[i]; }
  T& back() { return items[count - 1]; }
  T* data() { return items; }
  const T* data() const { return items; }
  size_t size() const { return count; }
  bool empty() const { return count == 0; }

 private:
  T* items = nullptr;
  size_t count = 0;
  size_t capacity = 0;
};

}  // namespace news
