#pragma once

// The calculator (spec pim-calculator, task 14.1): a pocket calculator that
// works as typed, so 2 + 3 x 4 = 20 (owner, 2026-12-12), with % as on a
// pocket calculator: 200 + 10% = 220, 200 - 10% = 180, 200 x 10% = 20,
// 200 / 10% = 2000, and 10% alone = 0.1. Numbers are doubles; entry stops
// at kCalcMaxDigits digits and results show up to 12 significant digits.
#include <PimItem.h>

#include <cstddef>
#include <cstdint>

namespace pim::ui {

enum class CalcKey : uint8_t {
  Digit0 = 0,  // Digit0 + n is the digit n
  Point = 10,
  Add,
  Subtract,
  Multiply,
  Divide,
  Equals,
  Percent,
  Sign,
  Clear,      // clears all but the memory
  Backspace,  // removes the last digit typed
  MemoryClear,
  MemoryRecall,
  MemoryAdd,
  MemorySubtract,
};

constexpr uint8_t kCalcMaxDigits = 12;
constexpr size_t kCalcDisplayMax = 24;  // display text, with its terminator

// What is kept across sleep (settings area 12, on this device).
struct CalculatorState {
  double memory = 0;
  double value = 0;  // the number shown
  PVector<RawField> unknown;
};
CalculatorState decodeCalculator(const PVector<RawField>& fields);
PVector<RawField> encodeCalculator(const CalculatorState& state);

class Calculator {
 public:
  void press(CalcKey key);
  // The number shown, as typed or as a result. In error: "" (show Error).
  void display(char* out, size_t size) const;
  bool error() const { return failed; }
  double value() const;  // 0 in error
  double memory() const { return stored; }
  // Restores the memory and the number shown, with no sum pending.
  void restore(const CalculatorState& state);
  CalculatorState state() const;

 private:
  enum class Op : uint8_t { None, Add, Subtract, Multiply, Divide };
  static Op opOf(CalcKey key);
  void clearAll();
  void typeDigit(char digit);
  void typePoint();
  void finishEntry();  // the typed number becomes `shown`
  void operate(Op op);
  void equals();
  void percent();
  void changeSign();
  void showResult(double result);
  double apply(double left, Op op, double right);

  char entry[kCalcMaxDigits + 3] = {};  // digits and a point, no sign
  uint8_t entryLength = 0;
  bool entering = false;  // a number is being typed
  bool negative = false;  // the typed number's sign
  double shown = 0;
  double total = 0;  // the left side of the pending operation
  Op pending = Op::None;
  bool afterOperator = false;  // an operator was the last key
  Op lastOp = Op::None;        // for = again
  double lastOperand = 0;
  double stored = 0;
  bool failed = false;
};

// A number as the display shows it: up to 12 significant digits, no
// trailing zeros, exponent form when it needs it. False if it can't be shown.
bool formatCalcNumber(double value, char* out, size_t size);

}  // namespace pim::ui
