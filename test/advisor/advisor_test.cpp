#include <gtest/gtest.h>
#include "advisor.h"
#include "catalog_loader.h"

using namespace std;

// ---------- a small world built by hand ----------

static Course course(const string& code, CourseCategory cat, const string& area, double credits,
                     const string& name = "") {
    Course c;
    c.code = code;
    c.category = cat;
    c.distArea = area;
    c.credits = credits;
    c.name = name.empty() ? code + " title" : name;
    return c;
}

static Courses smallCatalog() {
    Courses c;
    for (const Course& x : {
             course("CS110", CourseCategory::CS, "MT", 4, "Introduction to Computing"),
             course("CS210", CourseCategory::CS, "", 4),
             course("CS410", CourseCategory::CS, "", 3),
             course("CS451", CourseCategory::CS, "", 3), course("CS651", CourseCategory::CS, "", 3),
             course("CS436", CourseCategory::CS, "", 3), course("CS437", CourseCategory::CS, "", 3),
             course("MATH140", CourseCategory::DISTRIBUTION, "MT", 4),
             course("PHYSIC113", CourseCategory::DISTRIBUTION, "NS", 4),
             course("ENGL101", CourseCategory::GEN_ED, "", 3), course("ENGL102", CourseCategory::GEN_ED, "", 3),
             course("ART100", CourseCategory::DISTRIBUTION, "AR", 3),
             course("PHIL100", CourseCategory::DISTRIBUTION, "HU", 3),
             course("PHIL108", CourseCategory::DISTRIBUTION, "HU", 3),
             course("MUSIC111", CourseCategory::DISTRIBUTION, "", 3) })
        c.add(x);
    return c;
}

static MajorRules smallRules(double creditsRequired = 0) {
    MajorVersion current;
    current.id = "new";
    current.label = "Declared Spring 2023 or later";
    current.declaredFrom = "2023SP";
    current.core = { { "CS110" }, { "CS210" }, { "CS410" }, { "CS451", "CS651" } };
    current.capstone = "CS410";
    current.electives = { 1, { "CS436", "CS437" }, "" };
    current.mathScience = { { "MATH140" }, { "PHYSIC113" } };

    MajorVersion older = current;
    older.id = "old";
    older.label = "Declared before Spring 2023";
    older.declaredFrom = "";
    older.declaredBefore = "2023SP";
    older.scienceElectives = { 1, {}, "One science course" };

    MajorRules rules;
    rules.program = "Test B.S.";
    rules.creditsRequired = creditsRequired;
    rules.versions = { current, older };
    rules.distributionProgram = "BS";
    rules.genEdCourses = { { "ENGL101" }, { "ENGL102" } };
    rules.genEdSlots = { { "FYS", "First-Year Seminar", "", "SOPHOMORE" } };
    return rules;
}

static vector<DistributionRule> smallDistribution() {
    DistributionRule arts{ "BS", { "AR", "HU" }, 2, { { "AR", 1 }, { "HU", 1 } }, "" };
    DistributionRule science{ "BS", { "MT", "NS" }, 2, { { "NS", 1 } }, "Calculus II or higher" };
    DistributionRule other{ "BA", { "SB" }, 3, {}, "" };   // another program: ignored
    return { arts, science, other };
}

static Student student(const string& declaredTerm = "2024FA") {
    StudentInfo info;
    info.name = "Test Student";
    info.declaredTerm = declaredTerm;
    return Student(info);
}

static CourseRecord done(const string& code, const string& grade = "A", double credits = 3) {
    return { code, "2024FA", grade, credits, CourseStatus::COMPLETED, CourseSource::UMB };
}
static CourseRecord taking(const string& code, double credits = 3) {
    return { code, "2026FA", "", credits, CourseStatus::IN_PROGRESS, CourseSource::UMB };
}

static AuditReport run(const Student& s, const vector<PlannedCourse>& planned = {},
                       const map<string, ReqStatus>& slots = {}, double creditsRequired = 0) {
    return auditStudent(s, smallCatalog(), smallRules(creditsRequired), smallDistribution(), planned, slots);
}

static const RequirementGroupStatus& group(const AuditReport& r, const string& id) {
    for (const auto& g : r.groups) if (g.id == id) return g;
    throw runtime_error("no group " + id);
}

static vector<string> codes(const RequirementGroupStatus& g) {
    vector<string> out;
    for (const auto& i : g.items) out.push_back(i.code);
    return out;
}

static const RequirementItemStatus& itemAt(const AuditReport& r, const string& groupId, const string& code) {
    for (const auto& i : group(r, groupId).items) if (i.code == code) return i;
    throw runtime_error("no item " + code + " in " + groupId);
}

// ---------- version ----------

TEST(AdvisorTest, PicksVersionFromDeclaredTerm) {
    EXPECT_EQ(run(student("2024FA")).versionId, "new");
    AuditReport old = run(student("2022FA"));
    EXPECT_EQ(old.versionId, "old");
    EXPECT_EQ(itemAt(old, "math_science", "SCIELEC").auditOnly, true);   // only the old version has it
}

TEST(AdvisorTest, UnknownDeclaredTermWarnsAndUsesFirstVersion) {
    AuditReport r = run(student(""));
    EXPECT_EQ(r.versionId, "new");
    ASSERT_FALSE(r.warnings.empty());
    EXPECT_NE(r.warnings[0].find("declared term"), string::npos);
}

// ---------- empty student: everything remaining ----------

TEST(AdvisorTest, NewStudentHasEveryRequirementRemaining) {
    AuditReport r = run(student());
    EXPECT_EQ(codes(group(r, "cs")), (vector<string>{ "CS110", "CS210", "CS410", "CS451" }));
    EXPECT_EQ(codes(group(r, "math_science")), (vector<string>{ "MATH140", "PHYSIC113" }));
    EXPECT_EQ(codes(group(r, "elective")), (vector<string>{ "CS4XX" }));
    // ENGL101, ENGL102, FYS, then distribution: AR, HU, NS, and one more MT or NS
    EXPECT_EQ(codes(group(r, "gen_ed")), (vector<string>{ "ENGL101", "ENGL102", "FYS", "AR", "HU", "NS", "MT/NS" }));
    for (const auto& g : r.groups) {
        EXPECT_EQ(g.done(), 0) << g.id;
        for (const auto& i : g.items) EXPECT_EQ(i.status, ReqStatus::REMAINING) << i.code;
    }
    EXPECT_EQ(r.summary.requirementsLeft, 4 + 2 + 1 + 7);
}

TEST(AdvisorTest, ItemDetails) {
    AuditReport r = run(student());
    const auto& cs110 = itemAt(r, "cs", "CS110");
    EXPECT_EQ(cs110.title, "Introduction to Computing");
    EXPECT_EQ(cs110.credits, 4);
    EXPECT_FALSE(cs110.isPlaceholder);
    EXPECT_EQ(itemAt(r, "cs", "CS451").note, "Any of: CS451, CS651");
    EXPECT_EQ(itemAt(r, "cs", "CS410").note, "Capstone");
    EXPECT_TRUE(itemAt(r, "elective", "CS4XX").isPlaceholder);
    EXPECT_TRUE(itemAt(r, "gen_ed", "FYS").auditOnly);
    EXPECT_EQ(itemAt(r, "gen_ed", "MT/NS").title, "Mathematics or Natural Sciences");
    EXPECT_EQ(itemAt(r, "gen_ed", "NS").note, "Calculus II or higher");
}

// ---------- statuses ----------

TEST(AdvisorTest, DoneInProgressPlanned) {
    Student s = student();
    s.addRecord(done("CS110", "A", 4));
    s.addRecord(taking("CS210", 4));
    AuditReport r = run(s, { { "CS410", "2027SP" } });
    EXPECT_EQ(itemAt(r, "cs", "CS110").status, ReqStatus::DONE);
    EXPECT_EQ(itemAt(r, "cs", "CS210").status, ReqStatus::IN_PROGRESS);
    EXPECT_EQ(itemAt(r, "cs", "CS410").status, ReqStatus::PLANNED);
    EXPECT_EQ(group(r, "cs").done(), 1);
    EXPECT_EQ(r.summary.inProgressCount, 1);
    EXPECT_EQ(r.summary.creditsEarned, 4);
    EXPECT_EQ(r.summary.creditsInProgress, 4);
    EXPECT_EQ(r.summary.creditsPlanned, 3);
    EXPECT_DOUBLE_EQ(r.summary.gpa, 4.0);
}

TEST(AdvisorTest, PlannedCourseOutsideTheCatalogUsesTheGivenCredits) {
    Student s = student();
    AuditReport r = run(s, { { "ART104L", "2027SP", 3 } });   // not in the catalog: credits from the audit
    EXPECT_EQ(r.summary.creditsPlanned, 3);
    AuditReport unknown = run(s, { { "ART104L", "2027SP" } });   // no credits given and no catalog entry
    EXPECT_EQ(unknown.summary.creditsPlanned, 0);
}

TEST(AdvisorTest, FailedCourseDoesNotCount) {
    Student s = student();
    s.addRecord(done("CS110", "F", 4));
    EXPECT_EQ(itemAt(run(s), "cs", "CS110").status, ReqStatus::REMAINING);
}

TEST(AdvisorTest, BestAlternativeWins) {
    Student s = student();
    s.addRecord(done("CS651"));
    AuditReport r = run(s, { { "CS451", "2027SP" } });
    // done CS651 beats planned CS451; CS451 is then a leftover free elective
    EXPECT_EQ(itemAt(r, "cs", "CS651").status, ReqStatus::DONE);
    EXPECT_EQ(itemAt(r, "elective", "CS451").status, ReqStatus::PLANNED);
}

TEST(AdvisorTest, PlannedCourseAlreadyTakenIsIgnored) {
    Student s = student();
    s.addRecord(done("CS110", "A", 4));
    AuditReport r = run(s, { { "CS110", "2027SP" } });
    EXPECT_EQ(itemAt(r, "cs", "CS110").status, ReqStatus::DONE);
    EXPECT_EQ(r.summary.creditsPlanned, 0);
}

// ---------- each course counts once ----------

TEST(AdvisorTest, ElectiveFilledOnceExtraBecomesFreeElective) {
    Student s = student();
    s.addRecord(done("CS436"));
    s.addRecord(done("CS437"));
    AuditReport r = run(s);
    // one CS elective slot: CS436 (first by code); CS437 is left over
    EXPECT_EQ(codes(group(r, "elective")), (vector<string>{ "CS436", "CS437" }));
    EXPECT_EQ(itemAt(r, "elective", "CS437").note, "Free elective");
}

TEST(AdvisorTest, CoreCourseNeverUsedAsElective) {
    Courses catalog = smallCatalog();
    MajorRules rules = smallRules();
    rules.versions[0].electives.from.push_back("CS410");   // CS410 is core AND on the elective list
    Student s = student();
    s.addRecord(done("CS410"));
    AuditReport r = auditStudent(s, catalog, rules, smallDistribution());
    EXPECT_EQ(itemAt(r, "cs", "CS410").status, ReqStatus::DONE);
    EXPECT_EQ(codes(group(r, "elective")), (vector<string>{ "CS4XX" }));
}

// ---------- distribution ----------

TEST(AdvisorTest, DistributionPerAreaThenPool) {
    Student s = student();
    s.addRecord(done("PHIL100"));
    s.addRecord(done("PHIL108"));
    s.addRecord(done("ART100"));
    AuditReport r = run(s);
    // AR <- ART100, HU <- PHIL100; the second HU course is a leftover (rule needs only 2)
    EXPECT_EQ(itemAt(r, "gen_ed", "ART100").status, ReqStatus::DONE);
    EXPECT_EQ(itemAt(r, "gen_ed", "PHIL100").status, ReqStatus::DONE);
    EXPECT_EQ(itemAt(r, "elective", "PHIL108").note, "Free elective");
}

TEST(AdvisorTest, MajorCourseAlsoCountsForDistribution) {
    Student s = student();
    s.addRecord(done("PHYSIC113", "A", 4));
    s.addRecord(done("CS110", "A", 4));   // area MT
    AuditReport r = run(s);
    EXPECT_EQ(itemAt(r, "math_science", "PHYSIC113").status, ReqStatus::DONE);
    EXPECT_EQ(itemAt(r, "gen_ed", "PHYSIC113").status, ReqStatus::DONE);   // NS slot
    EXPECT_EQ(itemAt(r, "gen_ed", "CS110").status, ReqStatus::DONE);       // MT/NS slot
    bool warned = false;
    for (const auto& w : r.warnings) warned |= w.find("both the major and a distribution") != string::npos;
    EXPECT_TRUE(warned);
}

// ---------- audit-only slots ----------

TEST(AdvisorTest, SlotStatusFromTheAudit) {
    AuditReport r = run(student("2022FA"), {}, { { "FYS", ReqStatus::DONE }, { "SCIELEC", ReqStatus::IN_PROGRESS } });
    EXPECT_EQ(itemAt(r, "gen_ed", "FYS").status, ReqStatus::DONE);
    EXPECT_EQ(itemAt(r, "math_science", "SCIELEC").status, ReqStatus::IN_PROGRESS);
    EXPECT_EQ(r.summary.inProgressCount, 1);
}

// ---------- free electives ----------

TEST(AdvisorTest, FreeElectiveSlotsCoverMissingCredits) {
    // Required credits still owed by the rules (each remaining item: its credits, or 3):
    // core 4+4+3+3, CS elective 3, math 4+4, ENGL 3+3, distribution 4 slots x 3 = 43.
    // FYS is audit-only and not counted. With 60 required, 17 credits are free: ceil(17/3) = 6 slots.
    AuditReport r = run(student(), {}, {}, 60);
    int free = 0;
    for (const auto& i : group(r, "elective").items) free += i.code == "FREE";
    EXPECT_EQ(free, 6);

    // Taking a course no requirement needs uses up a free slot.
    Student s = student();
    s.addRecord(done("MUSIC111"));
    AuditReport r2 = run(s, {}, {}, 60);
    int free2 = 0;
    for (const auto& i : group(r2, "elective").items) free2 += i.code == "FREE";
    EXPECT_EQ(free2, 5);   // 60 - 3 - 43 = 14 -> ceil(14/3) = 5
    EXPECT_EQ(itemAt(r2, "elective", "MUSIC111").status, ReqStatus::DONE);
}

// ---------- real data ----------

TEST(AdvisorRealDataTest, ShapeOfTheCsDegree) {
    Courses catalog;
    MajorRules rules;
    vector<string> errors;
    string dir = CATALOG_DIR;
    loadCourses(dir + "/cs_courses.json", dir + "/gen_ed_requirements.json", catalog, errors);
    loadCourseDetails(dir + "/course_details.json", catalog, errors);
    loadMajorRules(dir + "/major_requirements.json", rules, errors);
    vector<DistributionRule> dist = loadDistributionRules(dir + "/gen_ed_requirements.json", errors);

    Student s = student("2023FA");
    s.addRecord(done("CS110", "A", 4));
    s.addRecord(done("MATH140", "B+", 4));
    s.addRecord(taking("CS210", 4));
    AuditReport r = auditStudent(s, catalog, rules, dist, { { "CS451", "2027SP" } });

    EXPECT_EQ(r.versionId, "cs_bs_2023");
    EXPECT_EQ(group(r, "cs").total(), 13);
    EXPECT_EQ(group(r, "math_science").total(), 8);
    // ENGL101, ENGL102, 4 audit slots, distribution 2 + 4 + 2 + 1
    EXPECT_EQ(group(r, "gen_ed").total(), 2 + 4 + 9);
    EXPECT_EQ(itemAt(r, "cs", "CS451").status, ReqStatus::PLANNED);
    EXPECT_EQ(r.summary.creditsRequired, 120);
    EXPECT_EQ(r.summary.creditsEarned, 8);
    for (const auto& w : r.warnings) EXPECT_EQ(w.find("no distribution rules"), string::npos) << w;
}

// ---------- waived by standing ----------

static Student withCredits(double credits) {
    Student s = student();
    s.addRecord(done("MUSIC111", "A", credits));   // one big record is enough to set the standing
    return s;
}

TEST(AdvisorTest, FirstYearSeminarWaivedFromSophomore) {
    AuditReport report = run(withCredits(30));   // keep the report alive: itemAt returns a reference into it
    const auto& fys = itemAt(report, "gen_ed", "FYS");
    EXPECT_EQ(fys.status, ReqStatus::DONE);
    EXPECT_EQ(fys.note, "Waived: past the first year");
}

TEST(AdvisorTest, FirstYearSeminarStillRequiredForFreshman) {
    EXPECT_EQ(itemAt(run(withCredits(29)), "gen_ed", "FYS").status, ReqStatus::REMAINING);
}

TEST(AdvisorTest, AuditVerdictBeatsWaiver) {
    AuditReport r = run(withCredits(60), {}, { { "FYS", ReqStatus::REMAINING } });
    EXPECT_EQ(itemAt(r, "gen_ed", "FYS").status, ReqStatus::REMAINING);
}

// ---------- requirement explanations ----------

TEST(AdvisorExplanationTest, CompletedCourseIncludesEvidence) {
    Student s = student();
    ASSERT_TRUE(s.addRecord(done("CS110", "A", 4)));

    AuditReport report = run(s);
    const auto& item = itemAt(report, "cs", "CS110");

    EXPECT_EQ(item.status, ReqStatus::DONE);
    EXPECT_EQ(item.evidenceCourseCodes, (vector<string>{"CS110"}));
    EXPECT_FALSE(item.explanation.empty());
    EXPECT_NE(item.explanation.find("CS110"), string::npos);
    EXPECT_TRUE(item.reviewReasons.empty());
}

TEST(AdvisorExplanationTest, FailedCourseIsNotUsedAsEvidence) {
    Student s = student();
    ASSERT_TRUE(s.addRecord(done("CS110", "F", 4)));

    AuditReport report = run(s);
    const auto& item = itemAt(report, "cs", "CS110");

    EXPECT_EQ(item.status, ReqStatus::REMAINING);
    EXPECT_TRUE(item.evidenceCourseCodes.empty());
    EXPECT_FALSE(item.explanation.empty());
    EXPECT_TRUE(item.reviewReasons.empty());
}

TEST(AdvisorExplanationTest, MissingAuditVerdictNeedsReview) {
    AuditReport report = run(student());
    const auto& item = itemAt(report, "gen_ed", "FYS");

    EXPECT_TRUE(item.auditOnly);
    EXPECT_EQ(item.status, ReqStatus::REMAINING);
    EXPECT_FALSE(item.explanation.empty());
    EXPECT_FALSE(item.reviewReasons.empty());
    EXPECT_TRUE(item.evidenceCourseCodes.empty());
}

TEST(AdvisorExplanationTest, CompletedAuditVerdictNeedsNoReview) {
    AuditReport report = run(
        student(), {}, {{"FYS", ReqStatus::DONE}}
    );
    const auto& item = itemAt(report, "gen_ed", "FYS");

    EXPECT_EQ(item.status, ReqStatus::DONE);
    EXPECT_FALSE(item.explanation.empty());
    EXPECT_TRUE(item.reviewReasons.empty());

    // This verdict comes from the audit, not a matched course.
    EXPECT_TRUE(item.evidenceCourseCodes.empty());
}

TEST(AdvisorExplanationTest, WaiverClearsMissingVerdictWarning) {
    AuditReport report = run(withCredits(30));
    const auto& item = itemAt(report, "gen_ed", "FYS");

    EXPECT_EQ(item.status, ReqStatus::DONE);
    EXPECT_NE(item.explanation.find("Waived"), string::npos);
    EXPECT_TRUE(item.reviewReasons.empty());
    EXPECT_TRUE(item.evidenceCourseCodes.empty());
}

TEST(AdvisorExplanationTest, ExplicitRemainingVerdictOverridesWaiver) {
    AuditReport report = run(
        withCredits(60), {}, {{"FYS", ReqStatus::REMAINING}}
    );
    const auto& item = itemAt(report, "gen_ed", "FYS");

    EXPECT_EQ(item.status, ReqStatus::REMAINING);
    EXPECT_FALSE(item.explanation.empty());
    EXPECT_EQ(item.explanation.find("Waived"), string::npos);

    // An explicit unmet verdict is different from missing information.
    EXPECT_TRUE(item.reviewReasons.empty());
}

TEST(AdvisorExplanationTest, CountsRequirementsNeedingReview) {
    AuditReport missing = run(student());

    // In these toy rules, FYS is the only audit-only requirement
    // without a supplied verdict.
    EXPECT_EQ(missing.summary.needsReviewCount, 1);

    AuditReport confirmed = run(
        student(), {}, {{"FYS", ReqStatus::DONE}}
    );
    EXPECT_EQ(confirmed.summary.needsReviewCount, 0);

    AuditReport waived = run(withCredits(30));
    EXPECT_EQ(waived.summary.needsReviewCount, 0);
}

TEST(AdvisorExplanationTest, CompletedElectiveIncludesEvidence) {
    Student s = student();
    ASSERT_TRUE(s.addRecord(done("CS436")));

    AuditReport report = run(s);
    const auto& item = itemAt(report, "elective", "CS436");

    EXPECT_EQ(item.status, ReqStatus::DONE);
    EXPECT_EQ(item.evidenceCourseCodes, (vector<string>{"CS436"}));
    EXPECT_FALSE(item.explanation.empty());
    EXPECT_NE(item.explanation.find("CS436"), string::npos);
    EXPECT_TRUE(item.reviewReasons.empty());
}

TEST(AdvisorExplanationTest, EmptyElectiveSlotExplainsWhatRemains) {
    AuditReport report = run(student());
    const auto& item = itemAt(report, "elective", "CS4XX");

    EXPECT_TRUE(item.isPlaceholder);
    EXPECT_EQ(item.status, ReqStatus::REMAINING);
    EXPECT_FALSE(item.explanation.empty());
    EXPECT_TRUE(item.evidenceCourseCodes.empty());
}

TEST(AdvisorExplanationTest, InProgressElectiveIsNotCompleted) {
    Student s = student();
    ASSERT_TRUE(s.addRecord(taking("CS436")));

    AuditReport report = run(s);
    const auto& item = itemAt(report, "elective", "CS436");

    EXPECT_EQ(item.status, ReqStatus::IN_PROGRESS);
    EXPECT_EQ(item.evidenceCourseCodes, (vector<string>{"CS436"}));
    EXPECT_NE(item.explanation.find("in progress"), string::npos);
}

TEST(AdvisorExplanationTest, DistributionSlotIncludesMatchedCourse) {
    Student s = student();
    ASSERT_TRUE(s.addRecord(done("ART100")));

    AuditReport report = run(s);
    const auto& item = itemAt(report, "gen_ed", "ART100");

    EXPECT_EQ(item.status, ReqStatus::DONE);
    EXPECT_EQ(item.evidenceCourseCodes, (vector<string>{"ART100"}));
    EXPECT_FALSE(item.explanation.empty());
}

TEST(AdvisorExplanationTest, FreeElectiveIncludesEvidence) {
    Student s = student();
    ASSERT_TRUE(s.addRecord(done("MUSIC111")));

    AuditReport report = run(s);
    const auto& item = itemAt(report, "elective", "MUSIC111");

    EXPECT_EQ(item.status, ReqStatus::DONE);
    EXPECT_EQ(item.evidenceCourseCodes, (vector<string>{"MUSIC111"}));
    EXPECT_FALSE(item.explanation.empty());
}

TEST(AdvisorExplanationTest, EstimatedFreeSlotHasNoCourseEvidence) {
    AuditReport report = run(student(), {}, {}, 60);
    const auto& item = itemAt(report, "elective", "FREE");

    EXPECT_TRUE(item.isPlaceholder);
    EXPECT_EQ(item.status, ReqStatus::REMAINING);
    EXPECT_TRUE(item.evidenceCourseCodes.empty());
    EXPECT_NE(item.explanation.find("estimate"), string::npos);
}