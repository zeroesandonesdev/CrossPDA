// Fields typed on number pads and the email suggester (pim-apps-ui 20.1-20.3).
#include <PimClipboard.h>
#include <PimContacts.h>
#include <PimDateEntry.h>
#include <PimEmailSuggest.h>
#include <PimTaskEdit.h>
#include <gtest/gtest.h>

#include <cstring>
#include <string>
#include <vector>

using namespace pim;
using namespace pim::ui;

namespace {

// Types `keys` one at a time as the pad does: a digit that doesn't fit is refused.
std::string typeDate(const DateOrder order, const char* keys, const bool noYear = false) {
  char digits[kDateDigits];
  size_t count = 0;
  for (const char* k = keys; *k != '\0'; ++k) {
    if (dateDigitFits(order, digits, count, *k, noYear)) digits[count++] = *k;
  }
  char out[kDatePatternSize];
  fillDatePattern(order, digits, count, out, sizeof(out), noYear);
  return out;
}

std::vector<std::string> emailSuggestions(const char* text, size_t* from = nullptr) {
  const char* out[3];
  size_t start = 0;
  const size_t count = suggestEmail(text, std::strlen(text), out, 3, start);
  if (from) *from = start;
  return std::vector<std::string>(out, out + count);
}

}  // namespace

// ---- 20.1 Phone pad paste ----

TEST(PimPhonePad, PasteKeepsOnlyThePadsKeys) {
  PString kept;
  const char* clip = "Tel: +44 (0)7700-900123\n";
  keepAllowed(clip, std::strlen(clip), "0123456789+ ", kept);
  EXPECT_EQ(std::string(kept.c_str()), " +44 07700900123");
}

TEST(PimPhonePad, PasteOfNoDigitsKeepsNothing) {
  PString kept("x");
  keepAllowed("abc", 3, "0123456789+ ", kept);
  EXPECT_TRUE(kept.empty());
}

// ---- 20.2 Dates on the number pad ----

TEST(PimDateEntry, PatternFollowsTheDateOrder) {
  EXPECT_STREQ(datePattern(DateOrder::DayMonthYear), "DD/MM/YYYY");
  EXPECT_STREQ(datePattern(DateOrder::MonthDayYear), "MM/DD/YYYY");
  EXPECT_STREQ(datePattern(DateOrder::YearMonthDay), "YYYY-MM-DD");
}

// Spec "Birthday".
TEST(PimDateEntry, BirthdayFillsThePattern) {
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "24031980"), "24/03/1980");
  uint32_t date = 0;
  const std::string text = typeDate(DateOrder::DayMonthYear, "24031980");
  ASSERT_TRUE(parseContactDate(text.c_str(), text.size(), DateOrder::DayMonthYear, 20261214, date));
  EXPECT_EQ(date, 19800324u);
}

TEST(PimDateEntry, PartialInputStopsBeforeTheNextSeparator) {
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, ""), "");
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "2"), "2");
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "24"), "24");
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "240"), "24/0");
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "24031"), "24/03/1");
  EXPECT_EQ(typeDate(DateOrder::YearMonthDay, "20261"), "2026-1");
  EXPECT_EQ(typeDate(DateOrder::MonthDayYear, "1224"), "12/24");
  // The pattern's letters still to fill follow the typed part.
  const std::string typed = typeDate(DateOrder::DayMonthYear, "240");
  EXPECT_STREQ(datePattern(DateOrder::DayMonthYear) + typed.size(), "M/YYYY");
}

TEST(PimDateEntry, ExtraDigitsAreRefused) {
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "2403198012"), "24/03/1980");
  char out[kDatePatternSize];
  EXPECT_EQ(fillDatePattern(DateOrder::DayMonthYear, "2403198099", 10, out, sizeof(out)), 10u);
  EXPECT_STREQ(out, "24/03/1980");
}

TEST(PimDateEntry, ImpossibleMonthsAndDaysAreRefused) {
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "4"), "");      // no day 40-49
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "32"), "3");    // no day 32
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "00"), "0");    // no day 00
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "012"), "01");  // no month 2x
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "0113"), "01/1");
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "0100"), "01/0");
  EXPECT_EQ(typeDate(DateOrder::MonthDayYear, "13"), "1");
  EXPECT_EQ(typeDate(DateOrder::YearMonthDay, "202613"), "2026-1");
}

TEST(PimDateEntry, DayPastTheMonthsEndIsRefused) {
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "3102"), "31/0");  // 31 February
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "3104"), "31/0");  // 31 April
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "3004"), "30/04");
  EXPECT_EQ(typeDate(DateOrder::MonthDayYear, "023"), "02");  // no day in February starts with 3
  EXPECT_EQ(typeDate(DateOrder::MonthDayYear, "0229"), "02/29");
  EXPECT_EQ(typeDate(DateOrder::MonthDayYear, "0431"), "04/3");  // 31 April
  EXPECT_EQ(typeDate(DateOrder::YearMonthDay, "20260431"), "2026-04-3");
  // 29 February waits for the year: refused by its last digit in a common year.
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "29022023"), "29/02/202");
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "29022024"), "29/02/2024");
  EXPECT_EQ(typeDate(DateOrder::MonthDayYear, "02292100"), "02/29/210");  // 2100 is no leap year
  EXPECT_EQ(typeDate(DateOrder::YearMonthDay, "20230229"), "2023-02-2");
  EXPECT_EQ(typeDate(DateOrder::YearMonthDay, "20240229"), "2024-02-29");
  // A two-digit year is left to the parser.
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "290223"), "29/02/23");
  uint32_t date = 0;
  EXPECT_FALSE(parseContactDate("29/02/23", 8, DateOrder::DayMonthYear, 20261214, date));
  EXPECT_TRUE(parseContactDate("29/02/2024", 10, DateOrder::DayMonthYear, 20261214, date));
  EXPECT_EQ(date, 20240229u);
}

TEST(PimDateEntry, YearsBefore1900AreRefused) {
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "01011899"), "01/01/189");
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "01011900"), "01/01/1900");
  EXPECT_EQ(typeDate(DateOrder::YearMonthDay, "18990101"), "189");
  EXPECT_EQ(typeDate(DateOrder::YearMonthDay, "19000101"), "1900-01-01");
}

TEST(PimDateEntry, OkTakesNoYearTwoDigitOrFourDigitYears) {
  for (const DateOrder order : {DateOrder::DayMonthYear, DateOrder::MonthDayYear}) {
    EXPECT_FALSE(dateDigitsComplete(order, 0));
    EXPECT_FALSE(dateDigitsComplete(order, 3));
    EXPECT_TRUE(dateDigitsComplete(order, 4));
    EXPECT_FALSE(dateDigitsComplete(order, 5));
    EXPECT_TRUE(dateDigitsComplete(order, 6));
    EXPECT_FALSE(dateDigitsComplete(order, 7));
    EXPECT_TRUE(dateDigitsComplete(order, 8));
  }
  // Year first: the whole date, as four digits make only the year.
  EXPECT_FALSE(dateDigitsComplete(DateOrder::YearMonthDay, 4));
  EXPECT_FALSE(dateDigitsComplete(DateOrder::YearMonthDay, 6));
  EXPECT_TRUE(dateDigitsComplete(DateOrder::YearMonthDay, 8));
}

TEST(PimDateEntry, ShortFormsParseAsTypedDatesDo) {
  uint32_t date = 0;
  // No year: a birthday keeps none; a due date is the next such day.
  std::string text = typeDate(DateOrder::DayMonthYear, "2403");
  ASSERT_TRUE(parseContactDate(text.c_str(), text.size(), DateOrder::DayMonthYear, 20261214, date));
  EXPECT_EQ(date, 324u);
  ASSERT_TRUE(parseTypedDate(text.c_str(), text.size(), DateOrder::DayMonthYear, 20261214, date));
  EXPECT_EQ(date, 20270324u);
  // Two-digit years.
  text = typeDate(DateOrder::DayMonthYear, "240380");
  EXPECT_EQ(text, "24/03/80");
  ASSERT_TRUE(parseContactDate(text.c_str(), text.size(), DateOrder::DayMonthYear, 20261214, date));
  EXPECT_EQ(date, 19800324u);
  text = typeDate(DateOrder::MonthDayYear, "122427");
  ASSERT_TRUE(parseTypedDate(text.c_str(), text.size(), DateOrder::MonthDayYear, 20261214, date));
  EXPECT_EQ(date, 20271224u);
  text = typeDate(DateOrder::YearMonthDay, "20270314");
  EXPECT_EQ(text, "2027-03-14");
  ASSERT_TRUE(parseTypedDate(text.c_str(), text.size(), DateOrder::YearMonthDay, 20261214, date));
  EXPECT_EQ(date, 20270314u);
}

TEST(PimDateEntry, StartingDigitsComeFromTheShownDate) {
  char digits[kDateDigits];
  EXPECT_EQ(dateDigitsOf("24/03/1980", 10, digits), 8u);
  EXPECT_EQ(std::string(digits, 8), "24031980");
  EXPECT_EQ(dateDigitsOf("24/03", 5, digits), 4u);
  EXPECT_EQ(dateDigitsOf("2026-12-24 extra 99", 19, digits), 8u);
  EXPECT_EQ(std::string(digits, 8), "20261224");
}

// ---- The "No year" key (owner 2026-12-15) ----

TEST(PimDateEntry, NoYearPatternsTakeDayAndMonth) {
  EXPECT_STREQ(datePattern(DateOrder::DayMonthYear, true), "DD/MM");
  EXPECT_STREQ(datePattern(DateOrder::MonthDayYear, true), "MM/DD");
  EXPECT_STREQ(datePattern(DateOrder::YearMonthDay, true), "MM-DD");
  EXPECT_EQ(dateDigitLimit(true), 4u);
  EXPECT_EQ(typeDate(DateOrder::DayMonthYear, "240319", true), "24/03");
  EXPECT_EQ(typeDate(DateOrder::YearMonthDay, "0324", true), "03-24");
  EXPECT_EQ(typeDate(DateOrder::YearMonthDay, "13", true), "1");  // no month 13
  EXPECT_EQ(typeDate(DateOrder::YearMonthDay, "0229", true), "02-29");  // a birthday on 29 February
  EXPECT_EQ(typeDate(DateOrder::YearMonthDay, "0230", true), "02-0");  // no 3 for a February day
  for (const DateOrder order : {DateOrder::DayMonthYear, DateOrder::MonthDayYear, DateOrder::YearMonthDay}) {
    EXPECT_FALSE(dateDigitsComplete(order, 3, true));
    EXPECT_TRUE(dateDigitsComplete(order, 4, true));
  }
}

TEST(PimDateEntry, NoYearKeepsTheDayAndMonthTyped) {
  EXPECT_EQ(digitsKeptWithoutYear(DateOrder::DayMonthYear, 6), 4u);
  EXPECT_EQ(digitsKeptWithoutYear(DateOrder::MonthDayYear, 3), 3u);
  EXPECT_EQ(digitsKeptWithoutYear(DateOrder::YearMonthDay, 6), 0u);  // those were the year
}

// Year-month-day with no year: "03-24" is kept without a year.
TEST(PimDateEntry, NoYearBirthdayInYearMonthDayOrder) {
  const std::string text = typeDate(DateOrder::YearMonthDay, "0324", true);
  uint32_t date = 0;
  ASSERT_TRUE(parseContactDate(text.c_str(), text.size(), DateOrder::YearMonthDay, 20261214, date));
  EXPECT_EQ(date, 324u);
}

TEST(PimDateEntry, NoYearInMonthDayYearOrder) {
  const std::string text = typeDate(DateOrder::MonthDayYear, "1225", true);
  EXPECT_EQ(text, "12/25");
  uint32_t date = 0;
  ASSERT_TRUE(parseContactDate(text.c_str(), text.size(), DateOrder::MonthDayYear, 20261214, date));
  EXPECT_EQ(date, 1225u);
  EXPECT_EQ(typeDate(DateOrder::MonthDayYear, "13", true), "1");  // no month 13
}

// Each order: a date typed with no year reads back as the same year-less date
// and opens the pad again with No year on (emulator report 9: day-month order
// opened with it off, hinting "/YYYY"). Without the key, day-month and
// month-day still take the 4 digits (OK allows them); year-month-day can't.
TEST(PimDateEntry, YearLessDatesRoundTrip) {
  struct Case {
    DateOrder order;
    const char* keys;
  };
  const Case cases[] = {{DateOrder::DayMonthYear, "0103"}, {DateOrder::MonthDayYear, "0301"},
                        {DateOrder::YearMonthDay, "0301"}};
  for (const Case& c : cases) {
    const std::string text = typeDate(c.order, c.keys, true);
    uint32_t date = 0;
    ASSERT_TRUE(parseContactDate(text.c_str(), text.size(), c.order, 20261214, date)) << text;
    EXPECT_EQ(date, 301u) << text;  // 1 March, no year
    char digits[kDateDigits];
    bool noYear = false;
    const bool yearFirst = c.order == DateOrder::YearMonthDay;
    EXPECT_EQ(startingDateDigits(c.order, text.c_str(), text.size(), true, digits, noYear), 4u) << text;
    EXPECT_TRUE(noYear) << text;
    // Without the key (not a contact date) year-month-day starts empty.
    EXPECT_EQ(startingDateDigits(c.order, text.c_str(), text.size(), false, digits, noYear), yearFirst ? 0u : 4u)
        << text;
    EXPECT_FALSE(noYear);
  }
  // A whole date opens as it is, with its year.
  char digits[kDateDigits];
  bool noYear = true;
  EXPECT_EQ(startingDateDigits(DateOrder::DayMonthYear, "24/03/1980", 10, true, digits, noYear), 8u);
  EXPECT_FALSE(noYear);
  uint32_t date = 0;
  ASSERT_TRUE(parseContactDate("24/03/1980", 10, DateOrder::DayMonthYear, 20261214, date));
  EXPECT_EQ(date, 19800324u);
}

// Emulator report 9: the greyed hint follows No year in every order.
TEST(PimDateEntry, HintFollowsNoYear) {
  EXPECT_STREQ(datePatternRest(DateOrder::DayMonthYear, true, 0), "DD/MM");
  EXPECT_STREQ(datePatternRest(DateOrder::MonthDayYear, true, 0), "MM/DD");
  EXPECT_STREQ(datePatternRest(DateOrder::YearMonthDay, true, 0), "MM-DD");
  EXPECT_STREQ(datePatternRest(DateOrder::DayMonthYear, false, 3), "MM/YYYY");
  EXPECT_STREQ(datePatternRest(DateOrder::DayMonthYear, true, 3), "MM");
  EXPECT_STREQ(datePatternRest(DateOrder::YearMonthDay, true, 9), "");
}

// ---- 20.3 Email suggester ----

// Spec "Typing an address" (owner's example).
TEST(PimEmailSuggest, TypingAnAddress) {
  size_t from = 0;
  EXPECT_EQ(emailSuggestions("ben", &from), std::vector<std::string>{"@"});
  EXPECT_EQ(from, 3u);
  EXPECT_TRUE(emailSuggestions("ben@").empty());
  EXPECT_TRUE(emailSuggestions("ben@gmail").empty());
  EXPECT_EQ(emailSuggestions("ben@gmail.", &from), (std::vector<std::string>{".co.uk", ".com", ".mail"}));
  EXPECT_EQ(from, 9u);
  const std::vector<std::string> c = emailSuggestions("ben@gmail.c", &from);
  EXPECT_EQ(from, 9u);
  ASSERT_EQ(c.size(), 3u);
  EXPECT_EQ(c[0], ".co.uk");
  EXPECT_EQ(c[1], ".com");
  for (const std::string& ending : c) EXPECT_EQ(ending[1], 'c');
}

TEST(PimEmailSuggest, NarrowsByWhatFollowsTheFirstDot) {
  EXPECT_EQ(emailSuggestions("a@b.co."), std::vector<std::string>{".co.uk"});
  EXPECT_EQ(emailSuggestions("a@b.com"), std::vector<std::string>{".com.au"});
  EXPECT_EQ(emailSuggestions("a@b.n"), (std::vector<std::string>{".net", ".nl"}));
  EXPECT_EQ(emailSuggestions("a@b.or"), (std::vector<std::string>{".org", ".org.uk"}));
  EXPECT_TRUE(emailSuggestions("a@b.co.uk").empty());  // typed in full
  EXPECT_TRUE(emailSuggestions("a@b.zz").empty());
  // Capitals match too.
  EXPECT_EQ(emailSuggestions("Ben@Gmail.CO"), (std::vector<std::string>{".co.uk", ".com", ".com.au"}));
  // The ending replaces everything from the first dot after the "@".
  size_t from = 0;
  emailSuggestions("first.last@mail.server.c", &from);
  EXPECT_EQ(from, 15u);
}

TEST(PimEmailSuggest, NothingForEmptyOrSpacedText) {
  EXPECT_TRUE(emailSuggestions("").empty());
  EXPECT_TRUE(emailSuggestions("ben ").empty());
  EXPECT_TRUE(emailSuggestions("ben@.").empty());  // no domain name before the dot
  const char* out[1];
  size_t from = 0;
  EXPECT_EQ(suggestEmail("ben@gmail.", 10, out, 1, from), 1u);  // up to `max`
  EXPECT_STREQ(out[0], ".co.uk");
}
