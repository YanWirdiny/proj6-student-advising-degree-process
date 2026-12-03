#include <gtest/gtest.h>
#include <fstream>
#include <sstream>
#include "audit_parser.h"
#include "catalog_loader.h"

using namespace std;

// Text of test/fixtures/pseudo-audit_1.pdf (synthetic), produced by `pdftotext -layout`.
static string fixtureText() {
    ifstream in(string(PROJECT_DIR) + "/test/fixtures/pseudo-audit_1.txt");
    stringstream s;
    s << in.rdbuf();
    return s.str();
}

static const CourseRecord* find(const AuditData& a, const string& code) {
    for (const auto& r : a.records) if (r.code == code) return &r;
    return nullptr;
}

// ==================== the pseudo-audit ====================

TEST(AuditParserTest, Header) {
    AuditData a = parseAuditText(fixtureText());
    EXPECT_EQ(a.info.name, "Baptiste, Nadia R");
    EXPECT_EQ(a.info.schoolId, "09841176");
    EXPECT_EQ(a.programCode, "CMPSCI-BS");
    EXPECT_EQ(a.info.major, "COMPUTER SCIENCE, BACHELOR OF SCIENCE");
    EXPECT_EQ(a.info.catalogYear, "2024FA");
    EXPECT_EQ(a.info.declaredTerm, "2024FA");   // from the catalog year
    EXPECT_EQ(a.info.entryTerm, "2024FA");      // first UMB (non-transfer) term
    EXPECT_TRUE(isUsableAudit(a));
}

TEST(AuditParserTest, ReportedTotals) {
    AuditData a = parseAuditText(fixtureText());
    EXPECT_DOUBLE_EQ(a.reportedEarned, 103.0);
    EXPECT_DOUBLE_EQ(a.reportedInProgress, 24.0);
    EXPECT_DOUBLE_EQ(a.reportedGpa, 3.684);
}

TEST(AuditParserTest, EachCourseOnce) {
    // 11 transfer + 20 completed at UMB + 8 in progress; CS 110 alone is printed 4 times.
    AuditData a = parseAuditText(fixtureText());
    EXPECT_EQ(a.records.size(), 39u);
    int transfer = 0, inProgress = 0;
    for (const auto& r : a.records) {
        transfer   += r.source == CourseSource::TRANSFER;
        inProgress += r.status == CourseStatus::IN_PROGRESS;
    }
    EXPECT_EQ(transfer, 11);
    EXPECT_EQ(inProgress, 8);
}

TEST(AuditParserTest, RecordDetails) {
    AuditData a = parseAuditText(fixtureText());

    const CourseRecord* cs110 = find(a, "CS110");          // "23FL CS 110  4.00 TA-"
    ASSERT_NE(cs110, nullptr);
    EXPECT_EQ(cs110->term, "2023FA");
    EXPECT_EQ(cs110->credits, 4);
    EXPECT_EQ(cs110->grade, "T");
    EXPECT_EQ(cs110->source, CourseSource::TRANSFER);
    EXPECT_EQ(cs110->status, CourseStatus::COMPLETED);

    const CourseRecord* cs410 = find(a, "CS410");          // "26FL CS 410  3.00 IP"
    ASSERT_NE(cs410, nullptr);
    EXPECT_EQ(cs410->status, CourseStatus::IN_PROGRESS);
    EXPECT_EQ(cs410->grade, "");

    const CourseRecord* physics = find(a, "PHYSIC113");    // no space between subject and number
    ASSERT_NE(physics, nullptr);
    EXPECT_EQ(physics->grade, "B+");
    EXPECT_EQ(physics->source, CourseSource::UMB);

    EXPECT_NE(find(a, "PHIL207G"), nullptr);               // letter suffix
    EXPECT_NE(find(a, "CS285L"), nullptr);
    EXPECT_NE(find(a, "POLSCI8211"), nullptr);             // transfer equivalent, no space
    EXPECT_EQ(find(a, "CRW282")->grade, "P");              // pass grade
    EXPECT_EQ(find(a, "ART104L")->term, "2027SP");         // registered for next spring

    EXPECT_EQ(a.titles.at("CS451"), "Compilers");
    EXPECT_EQ(a.titles.at("LABOR210L"), "Labor&Working Class History");
}

TEST(AuditParserTest, RequirementVerdicts) {
    AuditData a = parseAuditText(fixtureText());
    ASSERT_EQ(a.requirements.size(), 9u);
    EXPECT_EQ(a.requirements[0].title, "GENERAL UNIVERSITY REQUIREMENTS FOR GRADUATION");
    EXPECT_EQ(a.requirements[0].status, ReqStatus::IN_PROGRESS);
    EXPECT_EQ(a.requirements[1].title, "APPLYING FOR GRADUATION");
    EXPECT_EQ(a.requirements[1].status, ReqStatus::REMAINING);

    EXPECT_EQ(a.slotStatus.at("WP"), ReqStatus::DONE);
    EXPECT_EQ(a.slotStatus.at("INTSEM"), ReqStatus::DONE);
    EXPECT_EQ(a.slotStatus.at("DV"), ReqStatus::IN_PROGRESS);
    EXPECT_EQ(a.slotStatus.count("FYS"), 0u);   // not on this audit
}

TEST(AuditParserTest, CrossCheckAgreesWithTheAudit) {
    AuditData a = parseAuditText(fixtureText());
    vector<string> warnings;
    Student s = buildStudent(a, warnings);
    EXPECT_TRUE(warnings.empty()) << warnings[0];
    EXPECT_DOUBLE_EQ(s.creditsCompleted(), 103.0);
    EXPECT_DOUBLE_EQ(s.creditsInProgress(), 24.0);
    EXPECT_NEAR(s.gpa(), 213.70 / 58.0, 1e-9);
    EXPECT_EQ(s.standing(), ClassStanding::SENIOR);
    vector<string> mismatches = crossCheck(s, a);
    EXPECT_TRUE(mismatches.empty()) << mismatches[0];
}

TEST(AuditParserTest, WarnsAboutDeclarationTerm) {
    AuditData a = parseAuditText(fixtureText());
    ASSERT_EQ(a.warnings.size(), 1u);
    EXPECT_NE(a.warnings[0].find("catalog year Fall 2024"), string::npos);
}

// ==================== edge cases ====================

TEST(AuditParserTest, NotAnAudit) {
    AuditData a = parseAuditText("Dear student,\nYour tuition bill is attached.\n");
    EXPECT_FALSE(isUsableAudit(a));
    EXPECT_TRUE(a.records.empty());
    bool mentioned = false;
    for (const auto& w : a.warnings) mentioned |= w.find("no course lines found") != string::npos;
    EXPECT_TRUE(mentioned);
}

TEST(AuditParserTest, CrossCheckReportsMismatch) {
    AuditData a = parseAuditText(fixtureText());
    a.reportedEarned = 110;
    vector<string> warnings;
    vector<string> mismatches = crossCheck(buildStudent(a, warnings), a);
    ASSERT_EQ(mismatches.size(), 1u);
    EXPECT_NE(mismatches[0].find("credits earned differ"), string::npos);
}

TEST(AuditParserTest, OldTransferGradeAndWinterTerm) {
    string text =
        "Prepared: 01/01/26 - 09:00 AM          12345678\n"
        "Doe, Jane\n"
        "Program code: CMPSCI-BS          Catalog year: 2020FL\n"
        "THIS DEGREE AUDIT REPORT IS BASED ON THE DATA\n"
        "     20WR CS 105        3.00 TR      INTRO COMPUTERS\n"
        "     21SP CS 110        4.00 F       Intro to Computing\n";
    AuditData a = parseAuditText(text);
    ASSERT_EQ(a.records.size(), 2u);
    EXPECT_EQ(a.records[0].term, "2020WI");
    EXPECT_EQ(a.records[0].source, CourseSource::TRANSFER);   // TR = transfer before 2011 rules
    EXPECT_EQ(a.records[1].grade, "F");
    EXPECT_EQ(a.info.catalogYear, "2020FA");
}

// ==================== into the Advisor ====================

TEST(AuditParserTest, AdvisorReadsThePseudoAudit) {
    string dir = CATALOG_DIR;
    Courses catalog;
    MajorRules rules;
    vector<string> errors;
    loadCourses(dir + "/cs_courses.json", dir + "/gen_ed_requirements.json", catalog, errors);
    loadCourseDetails(dir + "/course_details.json", catalog, errors);
    loadMajorRules(dir + "/major_requirements.json", rules, errors);
    vector<DistributionRule> dist = loadDistributionRules(dir + "/gen_ed_requirements.json", errors);

    AuditData a = parseAuditText(fixtureText());
    vector<string> warnings;
    Student s = buildStudent(a, warnings);
    AuditReport r = auditStudent(s, catalog, rules, dist, {}, a.slotStatus);

    EXPECT_EQ(r.versionId, "cs_bs_2023");   // catalog 2024FA
    auto status = [&](const string& groupId, const string& code) {
        for (const auto& g : r.groups)
            if (g.id == groupId)
                for (const auto& i : g.items) if (i.code == code) return i.status;
        ADD_FAILURE() << code << " not in " << groupId;
        return ReqStatus::REMAINING;
    };
    EXPECT_EQ(status("cs", "CS110"), ReqStatus::DONE);          // transfer counts
    EXPECT_EQ(status("cs", "CS446"), ReqStatus::DONE);
    EXPECT_EQ(status("cs", "CS449"), ReqStatus::IN_PROGRESS);
    EXPECT_EQ(status("cs", "CS451"), ReqStatus::IN_PROGRESS);
    EXPECT_EQ(status("cs", "CS410"), ReqStatus::IN_PROGRESS);
    EXPECT_EQ(status("elective", "CS430"), ReqStatus::IN_PROGRESS);
    EXPECT_EQ(status("elective", "CS438"), ReqStatus::IN_PROGRESS);
    EXPECT_EQ(status("math_science", "PHYSIC182"), ReqStatus::DONE);
    EXPECT_EQ(status("gen_ed", "WP"), ReqStatus::DONE);
    EXPECT_EQ(status("gen_ed", "DV"), ReqStatus::IN_PROGRESS);
    EXPECT_EQ(r.summary.creditsEarned, 103);
}
