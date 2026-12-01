#include <gtest/gtest.h>
#include "terms.h"

using namespace std;

TEST(TermsTest, OrderFollowsCalendar) {
    EXPECT_LT(termOrder("2023WI"), termOrder("2023SP"));
    EXPECT_LT(termOrder("2023SP"), termOrder("2023SU"));
    EXPECT_LT(termOrder("2023SU"), termOrder("2023FA"));
    EXPECT_LT(termOrder("2023FA"), termOrder("2024WI"));
    EXPECT_EQ(termOrder("2026FA"), termOrder("2026FA"));
}

TEST(TermsTest, RejectsMalformed) {
    for (const char* bad : { "", "2023", "2023sp", "23SP", "2023XX", "2023SPR", "20A3SP", "Fall 2023" })
        EXPECT_EQ(termOrder(bad), -1) << bad;
    EXPECT_FALSE(isValidTerm("2023sp"));
    EXPECT_TRUE(isValidTerm("2023SP"));
}

TEST(TermsTest, Label) {
    EXPECT_EQ(termLabel("2026FA"), "Fall 2026");
    EXPECT_EQ(termLabel("2027SP"), "Spring 2027");
    EXPECT_EQ(termLabel("bad"), "");
}

TEST(TermsTest, FromAuditFormat) {
    EXPECT_EQ(termFromAudit("26FL"), "2026FA");
    EXPECT_EQ(termFromAudit("23SP"), "2023SP");
    EXPECT_EQ(termFromAudit("24WR"), "2024WI");
    EXPECT_EQ(termFromAudit("23SU"), "2023SU");
    EXPECT_EQ(termFromAudit("2024FL"), "2024FA");   // catalog year format
    EXPECT_EQ(termFromAudit("2024WR"), "2024WI");
    for (const char* bad : { "", "26", "26FA", "202FL", "A6FL", "26fl", "2026FA" })
        EXPECT_EQ(termFromAudit(bad), "") << bad;
}

TEST(TermsTest, TermForDate) {
    EXPECT_EQ(termForDate(2027, 1), "2027WI");
    EXPECT_EQ(termForDate(2027, 2), "2027SP");
    EXPECT_EQ(termForDate(2027, 5), "2027SP");
    EXPECT_EQ(termForDate(2027, 6), "2027SU");
    EXPECT_EQ(termForDate(2026, 11), "2026FA");
}

TEST(TermsTest, NextRegularTerm) {
    EXPECT_EQ(nextRegularTerm("2026FA"), "2027SP");
    EXPECT_EQ(nextRegularTerm("2027SP"), "2027FA");
    EXPECT_EQ(nextRegularTerm("2027SU"), "2027FA");
    EXPECT_EQ(nextRegularTerm("2027WI"), "2027SP");
    EXPECT_EQ(nextRegularTerm("bad"), "");
}

TEST(TermsTest, AcademicYear) {
    EXPECT_EQ(academicYearOf("2026FA"), 2026);
    EXPECT_EQ(academicYearOf("2027SP"), 2026);
    EXPECT_EQ(academicYearOf("2027SU"), 2026);
    EXPECT_EQ(academicYearOf("2027FA"), 2027);
    EXPECT_EQ(academicYearOf("x"), -1);
}
