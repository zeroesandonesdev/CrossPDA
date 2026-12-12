#include "PimCalculator.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace pim::ui {

namespace {

constexpr double kMaxMagnitude = 1e100;  // larger results are an error
constexpr uint16_t kTagMemory = 1;
constexpr uint16_t kTagValue = 2;

bool readDouble(const RawField& field, double& out) {
  if (field.value.size() != 8) return false;
  uint64_t bits = 0;
  for (size_t i = 8; i > 0; --i) bits = (bits << 8) | field.value[i - 1];
  double value = 0;
  std::memcpy(&value, &bits, sizeof(value));
  if (!std::isfinite(value) || std::fabs(value) >= kMaxMagnitude) return false;
  out = std::fabs(value) < 1e-99 ? 0 : value;  // as showResult() shows it
  return true;
}

RawField doubleField(const uint16_t tag, const double value) {
  uint64_t bits = 0;
  std::memcpy(&bits, &value, sizeof(bits));
  RawField field;
  field.tag = tag;
  for (size_t i = 0; i < 8; ++i) {
    field.value.push_back(static_cast<uint8_t>(bits & 0xFF));
    bits >>= 8;
  }
  return field;
}

}  // namespace

CalculatorState decodeCalculator(const PVector<RawField>& fields) {
  CalculatorState state;
  for (const RawField& field : fields) {
    if (field.tag == kTagMemory) {
      readDouble(field, state.memory);
    } else if (field.tag == kTagValue) {
      readDouble(field, state.value);
    } else {
      state.unknown.push_back(field);
    }
  }
  return state;
}

PVector<RawField> encodeCalculator(const CalculatorState& state) {
  PVector<RawField> fields;
  fields.push_back(doubleField(kTagMemory, state.memory));
  fields.push_back(doubleField(kTagValue, state.value));
  for (const RawField& field : state.unknown) fields.push_back(field);
  return fields;
}

bool formatCalcNumber(const double value, char* out, const size_t size) {
  if (size == 0) return false;
  out[0] = '\0';
  if (!std::isfinite(value) || std::fabs(value) >= kMaxMagnitude) return false;
  if (value == 0) {  // never "-0"
    std::snprintf(out, size, "0");
    return true;
  }
  char text[32];
  std::snprintf(text, sizeof(text), "%.12g", value);
  // "1e+15" and "1e-05" as "1e15" and "1e-5".
  char* exponent = std::strchr(text, 'e');
  if (exponent != nullptr) {
    char* digits = exponent + 1;
    const bool minus = *digits == '-';
    if (*digits == '+' || *digits == '-') ++digits;
    while (*digits == '0' && digits[1] != '\0') ++digits;
    char tail[8];
    std::snprintf(tail, sizeof(tail), "%s%s", minus ? "-" : "", digits);
    std::snprintf(exponent + 1, sizeof(text) - static_cast<size_t>(exponent + 1 - text), "%s", tail);
  }
  if (std::strlen(text) + 1 > size) return false;
  std::snprintf(out, size, "%s", text);
  return true;
}

Calculator::Op Calculator::opOf(const CalcKey key) {
  switch (key) {
    case CalcKey::Add:
      return Op::Add;
    case CalcKey::Subtract:
      return Op::Subtract;
    case CalcKey::Multiply:
      return Op::Multiply;
    case CalcKey::Divide:
      return Op::Divide;
    default:
      return Op::None;
  }
}

void Calculator::press(const CalcKey key) {
  if (failed) {
    // After an error the next key starts a new sum (spec "Divide by zero").
    clearAll();
    const bool starts = static_cast<uint8_t>(key) <= static_cast<uint8_t>(CalcKey::Point) ||
                        key == CalcKey::MemoryRecall || key == CalcKey::MemoryClear;
    if (!starts) return;
  }
  const auto code = static_cast<uint8_t>(key);
  if (code <= 9) {
    typeDigit(static_cast<char>('0' + code));
    return;
  }
  switch (key) {
    case CalcKey::Point:
      typePoint();
      break;
    case CalcKey::Add:
    case CalcKey::Subtract:
    case CalcKey::Multiply:
    case CalcKey::Divide:
      operate(opOf(key));
      break;
    case CalcKey::Equals:
      equals();
      break;
    case CalcKey::Percent:
      percent();
      break;
    case CalcKey::Sign:
      changeSign();
      break;
    case CalcKey::Clear:
      clearAll();
      break;
    case CalcKey::Backspace:
      if (entering && entryLength > 0) entry[--entryLength] = '\0';
      break;
    case CalcKey::MemoryClear:
      stored = 0;
      break;
    case CalcKey::MemoryRecall:
      entering = false;
      afterOperator = false;
      shown = stored;
      break;
    case CalcKey::MemoryAdd:
    case CalcKey::MemorySubtract: {
      // A pending sum is finished first: 12 x 8.50 M+ adds 102.
      if (pending != Op::None && !afterOperator) {
        equals();
      } else {
        finishEntry();
      }
      if (failed) break;
      const double before = stored;
      stored = key == CalcKey::MemoryAdd ? stored + shown : stored - shown;
      if (std::fabs(stored) < 1e-12 * std::max(std::fabs(before), std::fabs(shown))) stored = 0;
      if (!std::isfinite(stored) || std::fabs(stored) >= kMaxMagnitude) {
        stored = before;  // memory unchanged; the sum shows Error
        showResult(NAN);
      }
      break;
    }
    default:
      break;
  }
}

void Calculator::clearAll() {
  std::memset(entry, 0, sizeof(entry));
  entryLength = 0;
  entering = false;
  negative = false;
  shown = 0;
  total = 0;
  pending = Op::None;
  afterOperator = false;
  lastOp = Op::None;
  lastOperand = 0;
  failed = false;
}

void Calculator::typeDigit(const char digit) {
  if (!entering) {
    entryLength = 0;
    entry[0] = '\0';
    negative = false;
    entering = true;
  }
  afterOperator = false;
  uint8_t digits = 0;
  for (uint8_t i = 0; i < entryLength; ++i) digits += entry[i] != '.' ? 1 : 0;
  if (entryLength == 1 && entry[0] == '0') {
    entryLength = 0;  // a leading zero is replaced
    digits = 0;
  }
  if (digits >= kCalcMaxDigits) return;
  entry[entryLength++] = digit;
  entry[entryLength] = '\0';
}

void Calculator::typePoint() {
  if (!entering) {
    entryLength = 0;
    negative = false;
    entering = true;
  }
  afterOperator = false;
  if (std::memchr(entry, '.', entryLength) != nullptr) return;
  if (entryLength == 0) entry[entryLength++] = '0';
  entry[entryLength++] = '.';
  entry[entryLength] = '\0';
}

void Calculator::finishEntry() {
  if (!entering) return;
  entering = false;
  shown = entryLength > 0 ? std::strtod(entry, nullptr) : 0;
  if (negative) shown = -shown;
}

double Calculator::value() const {
  if (failed) return 0;
  if (entering) {
    const double typed = entryLength > 0 ? std::strtod(entry, nullptr) : 0;
    return negative ? -typed : typed;
  }
  return shown;
}

double Calculator::apply(const double left, const Op op, const double right) {
  double result = right;
  switch (op) {
    case Op::Add:
      result = left + right;
      break;
    case Op::Subtract:
      result = left - right;
      break;
    case Op::Multiply:
      return left * right;
    case Op::Divide:
      return right == 0 ? NAN : left / right;
    case Op::None:
      return right;
  }
  // 0.1 + 0.2 - 0.3 is 0, not 5.6e-17.
  if (std::fabs(result) < 1e-12 * std::max(std::fabs(left), std::fabs(right))) result = 0;
  return result;
}

void Calculator::showResult(const double result) {
  entering = false;
  if (!std::isfinite(result) || std::fabs(result) >= kMaxMagnitude) {
    failed = true;
    pending = Op::None;
    lastOp = Op::None;
    shown = 0;
    total = 0;
    return;
  }
  shown = std::fabs(result) < 1e-99 ? 0 : result;
}

void Calculator::operate(const Op op) {
  if (afterOperator) {  // an operator straight after another replaces it
    pending = op;
    return;
  }
  finishEntry();
  if (pending != Op::None) {
    showResult(apply(total, pending, shown));
    if (failed) return;
  }
  total = shown;
  pending = op;
  afterOperator = true;
}

void Calculator::equals() {
  finishEntry();
  if (pending != Op::None) {
    const double operand = shown;
    const Op op = pending;
    pending = Op::None;
    showResult(apply(total, op, operand));
    if (!failed) {
      lastOp = op;
      lastOperand = operand;
    }
  } else if (lastOp != Op::None) {  // = again repeats the last operation
    showResult(apply(shown, lastOp, lastOperand));
  }
  afterOperator = false;
  total = shown;
}

void Calculator::percent() {
  finishEntry();
  const double x = shown;
  double result = x / 100;
  switch (pending) {
    case Op::Add:
    case Op::Subtract:
      // Through apply(), so 0.07 - 100% is 0, not 7e-18.
      result = apply(total, pending, total * x / 100);
      break;
    case Op::Multiply:
      result = total * x / 100;
      break;
    case Op::Divide:
      result = x == 0 ? NAN : total / (x / 100);
      break;
    case Op::None:
      break;
  }
  pending = Op::None;
  lastOp = Op::None;
  afterOperator = false;
  showResult(result);
  total = shown;
}

void Calculator::changeSign() {
  if (entering) {
    negative = !negative;
  } else if (afterOperator || (shown == 0 && pending == Op::None)) {  // the next number starts negative
    entering = true;
    entryLength = 0;
    entry[0] = '\0';
    negative = true;
    afterOperator = false;
  } else if (shown != 0) {
    shown = -shown;
  }
}

void Calculator::display(char* out, const size_t size) const {
  if (size == 0) return;
  out[0] = '\0';
  if (failed) return;
  if (entering) {
    std::snprintf(out, size, "%s%s", negative ? "-" : "", entryLength > 0 ? entry : "0");
    return;
  }
  formatCalcNumber(shown, out, size);
}

void Calculator::restore(const CalculatorState& state) {
  clearAll();
  const auto clean = [](const double v) {
    return std::isfinite(v) && std::fabs(v) < kMaxMagnitude && std::fabs(v) >= 1e-99 ? v : 0;
  };
  stored = clean(state.memory);
  shown = clean(state.value);
  total = shown;
}

CalculatorState Calculator::state() const {
  CalculatorState saved;
  saved.memory = stored;
  saved.value = value();
  return saved;
}

}  // namespace pim::ui
