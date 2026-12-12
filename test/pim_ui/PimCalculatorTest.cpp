#include <PimCalculator.h>
#include <PimSettings.h>
#include <gtest/gtest.h>

#include <cmath>
#include <string>

#include "../pim_store/StoreFixture.h"

using namespace pim;
using namespace pim::ui;

namespace {

// Presses each character: digits, '.', + - * / = %, 's' sign, 'c' clear,
// 'b' backspace, then 'C' 'R' 'P' 'M' for MC, MR, M+, M-.
void type(Calculator& calc, const char* keys) {
  for (const char* k = keys; *k != '\0'; ++k) {
    CalcKey key = CalcKey::Clear;
    switch (*k) {
      case '.':
        key = CalcKey::Point;
        break;
      case '+':
        key = CalcKey::Add;
        break;
      case '-':
        key = CalcKey::Subtract;
        break;
      case '*':
        key = CalcKey::Multiply;
        break;
      case '/':
        key = CalcKey::Divide;
        break;
      case '=':
        key = CalcKey::Equals;
        break;
      case '%':
        key = CalcKey::Percent;
        break;
      case 's':
        key = CalcKey::Sign;
        break;
      case 'c':
        key = CalcKey::Clear;
        break;
      case 'b':
        key = CalcKey::Backspace;
        break;
      case 'C':
        key = CalcKey::MemoryClear;
        break;
      case 'R':
        key = CalcKey::MemoryRecall;
        break;
      case 'P':
        key = CalcKey::MemoryAdd;
        break;
      case 'M':
        key = CalcKey::MemorySubtract;
        break;
      default:
        key = static_cast<CalcKey>(*k - '0');
        break;
    }
    calc.press(key);
  }
}

std::string shown(const Calculator& calc) {
  char text[kCalcDisplayMax];
  calc.display(text, sizeof(text));
  return text;
}

std::string run(const char* keys) {
  Calculator calc;
  type(calc, keys);
  return calc.error() ? "Error" : shown(calc);
}

}  // namespace

TEST(PimCalculator, KitOrder) { EXPECT_EQ(run("12*8.50="), "102"); }

TEST(PimCalculator, DivideByZeroThenNewSum) {
  Calculator calc;
  type(calc, "5/0=");
  EXPECT_TRUE(calc.error());
  EXPECT_EQ(shown(calc), "");
  EXPECT_EQ(calc.value(), 0);
  type(calc, "7");
  EXPECT_FALSE(calc.error());
  EXPECT_EQ(shown(calc), "7");
  type(calc, "+1=");
  EXPECT_EQ(shown(calc), "8");
  // An operator after an error only clears.
  type(calc, "1/0=+");
  EXPECT_FALSE(calc.error());
  EXPECT_EQ(shown(calc), "0");
}

TEST(PimCalculator, AsTyped) {
  EXPECT_EQ(run("2+3*4="), "20");
  EXPECT_EQ(run("10-4/2="), "3");
  // The running total shows when the next operator is pressed.
  Calculator calc;
  type(calc, "2+3*");
  EXPECT_EQ(shown(calc), "5");
}

TEST(PimCalculator, PercentAsOnAPocketCalculator) {
  EXPECT_EQ(run("200+10%"), "220");
  EXPECT_EQ(run("200-10%"), "180");
  EXPECT_EQ(run("200*10%"), "20");
  EXPECT_EQ(run("200/10%"), "2000");
  EXPECT_EQ(run("10%"), "0.1");
  EXPECT_EQ(run("200+10%="), "220");  // = after % changes nothing
  EXPECT_EQ(run("200/0%"), "Error");
}

TEST(PimCalculator, EqualsAgainRepeats) {
  EXPECT_EQ(run("2+3==="), "11");
  EXPECT_EQ(run("2*3=="), "18");
  EXPECT_EQ(run("5*="), "25");  // the shown number is the second operand
}

TEST(PimCalculator, OperatorReplacesOperator) {
  EXPECT_EQ(run("8+-*2="), "16");
  EXPECT_EQ(run("8*-3="), "5");
}

TEST(PimCalculator, ChangeSign) {
  EXPECT_EQ(run("5s"), "-5");
  EXPECT_EQ(run("5ss"), "5");
  EXPECT_EQ(run("5+s3="), "2");
  EXPECT_EQ(run("2+3=s"), "-5");
  EXPECT_EQ(run("0s"), "-0");  // typing a negative number
  EXPECT_EQ(run("s"), "-0");     // a fresh calculator starts a negative number
  EXPECT_EQ(run("s5+1="), "-4");
  EXPECT_EQ(run("2-2=s"), "-0");  // on a result of 0, too
}

TEST(PimCalculator, EntryAndBackspace) {
  EXPECT_EQ(run("007"), "7");
  EXPECT_EQ(run(".5"), "0.5");
  EXPECT_EQ(run("1..2."), "1.2");
  EXPECT_EQ(run("123b"), "12");
  EXPECT_EQ(run("1bb"), "0");
  EXPECT_EQ(run("1234567890123"), "123456789012");  // 12 digits at most
  EXPECT_EQ(run("1.23456789012345"), "1.23456789012");
  EXPECT_EQ(run("12+3c"), "0");
}

TEST(PimCalculator, LongNumbersAndRounding) {
  EXPECT_EQ(run(".1+.2="), "0.3");
  EXPECT_EQ(run(".1+.2-.3="), "0");
  EXPECT_EQ(run("1/3="), "0.333333333333");
  EXPECT_EQ(run("2/3="), "0.666666666667");
  EXPECT_EQ(run("999999999999+1="), "1e12");
  EXPECT_EQ(run("1/100000="), "1e-5");
  EXPECT_EQ(run("123456789*1000="), "123456789000");
  EXPECT_EQ(run("1234567890*12345678901="), "1.52415787514e19");
  // Ten significant digits kept through a sum.
  EXPECT_EQ(run("1234567.891+0.001="), "1234567.892");
}

TEST(PimCalculator, OutOfRangeIsAnError) {
  Calculator calc;
  type(calc, "999999999999*========");  // 1e108, past 1e100
  EXPECT_TRUE(calc.error());
  char text[8];
  EXPECT_FALSE(formatCalcNumber(1e100, text, sizeof(text)));
  EXPECT_TRUE(formatCalcNumber(-0.0, text, sizeof(text)));
  EXPECT_STREQ(text, "0");
}

TEST(PimCalculator, Memory) {
  Calculator calc;
  type(calc, "12*8.50P");  // M+ finishes the sum first
  EXPECT_EQ(shown(calc), "102");
  EXPECT_EQ(calc.memory(), 102);
  type(calc, "cR");
  EXPECT_EQ(shown(calc), "102");
  type(calc, "2M");
  EXPECT_EQ(calc.memory(), 100);
  type(calc, "+R=");  // recall as the second number
  EXPECT_EQ(shown(calc), "102");
  type(calc, "C");
  EXPECT_EQ(calc.memory(), 0);
  // Memory outlives an error and a clear.
  type(calc, "5P1/0=c");
  EXPECT_EQ(calc.memory(), 5);
}

TEST(PimCalculator, AfterSleep) {
  // GIVEN 102 is in memory; the device sleeps (the state is saved to the
  // store) and wakes; memory recall gives 102.
  store_test::Device device;
  {
    store_test::Device::Session session(device);
    Calculator calc;
    type(calc, "12*8.50=P7");
    ASSERT_TRUE(session.store.writeSettings(kAreaCalculator, encodeCalculator(calc.state())));
  }
  store_test::Device::Session session(device);
  PVector<RawField> fields;
  ASSERT_TRUE(session.store.readSettings(kAreaCalculator, fields));
  Calculator calc;
  calc.restore(decodeCalculator(fields));
  EXPECT_EQ(shown(calc), "7");  // the number shown
  type(calc, "R");
  EXPECT_EQ(shown(calc), "102");
  type(calc, "+1=");
  EXPECT_EQ(shown(calc), "103");
}

TEST(PimCalculator, StateFieldsRoundTrip) {
  CalculatorState state;
  state.memory = -1.5;
  state.value = 1e-30;
  RawField extra;
  extra.tag = 9;
  extra.value.push_back(1);
  state.unknown.push_back(extra);
  const CalculatorState back = decodeCalculator(encodeCalculator(state));
  EXPECT_EQ(back.memory, -1.5);
  EXPECT_EQ(back.value, 1e-30);
  ASSERT_EQ(back.unknown.size(), 1u);
  EXPECT_EQ(back.unknown[0].tag, 9);
  // A wrong size or a value out of range keeps the default.
  PVector<RawField> bad;
  RawField shortField;
  shortField.tag = 1;
  shortField.value.push_back(0);
  bad.push_back(shortField);
  EXPECT_EQ(decodeCalculator(bad).memory, 0);
  CalculatorState huge;
  huge.memory = 1e200;
  EXPECT_EQ(decodeCalculator(encodeCalculator(huge)).memory, 0);
}

TEST(PimCalculator, PercentSnapsToZero) {
  EXPECT_EQ(run(".07-100%"), "0");
  EXPECT_EQ(run(".07+100%"), "0.14");
  // Pinned: % straight after an operator takes the total as the percentage.
  EXPECT_EQ(run("200+%"), "600");
}

TEST(PimCalculator, PinnedSequences) {
  EXPECT_EQ(run("2+3*="), "25");
  EXPECT_EQ(run("2+3=7="), "10");  // = on a new number repeats the last + 3 (as iOS and Casio do)
}

TEST(PimCalculator, MemoryWithSumsAndErrors) {
  Calculator calc;
  type(calc, "10+5M");  // M- finishes the sum first
  EXPECT_EQ(shown(calc), "15");
  EXPECT_EQ(calc.memory(), -15);
  Calculator after;
  type(after, "12*P3=");  // M+ straight after an operator adds the shown 12
  EXPECT_EQ(after.memory(), 12);
  EXPECT_EQ(shown(after), "36");
  Calculator recall;
  type(recall, "5P1/0=R");  // MR after an error starts a new sum with the memory
  EXPECT_FALSE(recall.error());
  EXPECT_EQ(shown(recall), "5");
  type(recall, "3+1=");
  EXPECT_EQ(shown(recall), "4");
  // Going out of range: Error, and the memory is unchanged.
  Calculator big;
  type(big, "999999999999*=======*10000=P");
  const double first = big.memory();
  EXPECT_GT(first, 9.9e99);
  type(big, "P");
  EXPECT_TRUE(big.error());
  EXPECT_EQ(big.memory(), first);
}

TEST(PimCalculator, KeysAfterAnError) {
  EXPECT_EQ(run("1/0=%"), "0");  // only clears
  EXPECT_EQ(run("1/0=s"), "0");
  EXPECT_EQ(run("1/0=.5"), "0.5");
}

TEST(PimCalculator, NegativeExponents) {
  EXPECT_EQ(run("1s/100000="), "-1e-5");
  EXPECT_EQ(run(".000001*.000001="), "1e-12");
  EXPECT_EQ(run("1/3/1000000="), "3.33333333333e-7");
}

TEST(PimCalculator, FormatBufferTooSmall) {
  char text[4] = "xyz";
  EXPECT_FALSE(formatCalcNumber(123456, text, sizeof(text)));
  EXPECT_STREQ(text, "");
  EXPECT_TRUE(formatCalcNumber(123, text, sizeof(text)));
  EXPECT_STREQ(text, "123");
}

TEST(PimCalculator, StateBytes) {
  CalculatorState state;
  state.memory = 1.0;
  const PVector<RawField> fields = encodeCalculator(state);
  ASSERT_GE(fields.size(), 1u);
  EXPECT_EQ(fields[0].tag, 1);
  const uint8_t one[] = {0, 0, 0, 0, 0, 0, 0xF0, 0x3F};
  ASSERT_EQ(fields[0].value.size(), 8u);
  for (size_t i = 0; i < 8; ++i) EXPECT_EQ(fields[0].value[i], one[i]) << i;
  // NaN, +inf, -1e200, a 9-byte field and a value below 1e-99 read as 0.
  for (const double bad : {std::nan(""), HUGE_VAL, -1e200, 1e-200}) {
    CalculatorState s;
    s.memory = bad;
    s.value = bad;
    const CalculatorState back = decodeCalculator(encodeCalculator(s));
    EXPECT_EQ(back.memory, 0);
    EXPECT_EQ(back.value, 0);
  }
  PVector<RawField> nine = encodeCalculator(state);
  nine[0].value.push_back(0);
  EXPECT_EQ(decodeCalculator(nine).memory, 0);
  // restore() cleans what it is given directly too.
  Calculator calc;
  CalculatorState odd;
  odd.value = 1e-200;
  odd.memory = std::nan("");
  calc.restore(odd);
  EXPECT_EQ(shown(calc), "0");
  EXPECT_EQ(calc.memory(), 0);
}
