#include <gtest/gtest.h>
#include <cstdio>
#include <fstream>
#include "app.h"
#include "plan_store.h"

using namespace std;
using P = PlacementProblem;

static const Courses& catalog() {
    static const AppData app = loadAppData(CATALOG_DIR);
    return app.catalog;
}

// A student in Fall 2026 (the current term):
//   CS110 A and MATH140 B in Fall 2025, CS240 A and CS210 F (failed) in Spring 2026, CS220 in progress.
// Catalog chains used below: CS110 -> CS210 -> CS310 (CS310 also needs CS220, CS240),
// CS220 -> CS420, and the co-requisites CS341 <-> CS341L.
static AuditData student() {
    AuditData a;
    a.records = {
        { "CS110",   "2025FA", "A", 4, CourseStatus::COMPLETED,   CourseSource::UMB },
        { "MATH140", "2025FA", "B", 4, CourseStatus::COMPLETED,   CourseSource::UMB },
        { "CS240",   "2026SP", "A", 3, CourseStatus::COMPLETED,   CourseSource::UMB },
        { "CS210",   "2026SP", "F", 3, CourseStatus::COMPLETED,   CourseSource::UMB },
        { "CS220",   "2026FA", "",  3, CourseStatus::IN_PROGRESS, CourseSource::UMB },
    };
    return a;
}

static const string kNow = "2026FA";

static Placement check(const vector<PlanEntry>& plan, const string& code, const string& term,
                       const string& movingId = "") {
    return checkPlacement(catalog(), student(), plan, code, term, kNow, movingId);
}

// ---- adding ----

TEST(CheckPlacementTest, AcceptsACourseWhosePrerequisitesAreDone) {
    Placement p = check({}, "MATH141", "2027SP");   // needs MATH140, done in 2025FA
    EXPECT_TRUE(p.ok()) << p.message;
    EXPECT_TRUE(p.message.empty());
    EXPECT_TRUE(p.courses.empty());
}

TEST(CheckPlacementTest, FailedAttemptCanBePlannedAgain) {
    EXPECT_TRUE(check({}, "CS210", "2027SP").ok());   // F in 2026SP; CS110 done
}

TEST(CheckPlacementTest, AcceptsAnyWayOfWritingTheCode) {
    EXPECT_TRUE(check({}, "math 141", "2027SP").ok());
}

TEST(CheckPlacementTest, InvalidTerm) {
    EXPECT_EQ(check({}, "MATH141", "2027XX").problem, P::INVALID_TERM);
    EXPECT_EQ(check({}, "MATH141", "").problem, P::INVALID_TERM);
}

TEST(CheckPlacementTest, UnknownCourse) {
    Placement p = check({}, "CS999", "2027SP");
    EXPECT_EQ(p.problem, P::UNKNOWN_COURSE);
    EXPECT_EQ(p.message, "unknown course CS999");
}

TEST(CheckPlacementTest, OnlyTermsAfterTheCurrentOne) {
    EXPECT_EQ(check({}, "MATH141", "2026FA").problem, P::PAST_TERM);   // the current term
    EXPECT_EQ(check({}, "MATH141", "2026SP").problem, P::PAST_TERM);
    EXPECT_TRUE(check({}, "MATH141", "2027WI").ok());                  // next term, even a winter session
}

TEST(CheckPlacementTest, AlreadyCompletedOrInProgress) {
    Placement done = check({}, "CS110", "2027SP");
    EXPECT_EQ(done.problem, P::ALREADY_TAKEN);
    EXPECT_EQ(done.message, "CS110 was completed in Fall 2025");
    Placement current = check({}, "CS220", "2027SP");
    EXPECT_EQ(current.problem, P::ALREADY_TAKEN);
    EXPECT_EQ(current.message, "CS220 is in progress in Fall 2026");
}

TEST(CheckPlacementTest, AlreadyPlanned) {
    vector<PlanEntry> plan = { { "e1", "MATH141", "2027SP" } };
    Placement p = check(plan, "MATH141", "2027FA");
    EXPECT_EQ(p.problem, P::ALREADY_PLANNED);
    EXPECT_EQ(p.message, "MATH141 is already planned in Spring 2027");
}

TEST(CheckPlacementTest, InProgressPrerequisiteCountsForLaterTerms) {
    EXPECT_TRUE(check({}, "CS420", "2027SP").ok());   // needs CS220, in progress now
}

TEST(CheckPlacementTest, NamesTheMissingPrerequisites) {
    Placement p = check({}, "CS310", "2027SP");   // CS210 was failed; CS220 in progress and CS240 done are fine
    EXPECT_EQ(p.problem, P::UNMET_PREREQS);
    EXPECT_EQ(p.message, "unmet prerequisites");
    EXPECT_EQ(p.courses, vector<string>({ "CS210" }));
}

TEST(CheckPlacementTest, PlannedPrerequisiteMustBeInAnEarlierTerm) {
    vector<PlanEntry> sameTerm = { { "e1", "CS210", "2027SP" } };
    EXPECT_EQ(check(sameTerm, "CS310", "2027SP").courses, vector<string>({ "CS210" }));
    vector<PlanEntry> earlier = { { "e1", "CS210", "2027SP" } };
    EXPECT_TRUE(check(earlier, "CS310", "2027FA").ok());
}

TEST(CheckPlacementTest, CorequisiteInTheSameTermIsEnough) {
    Placement alone = check({}, "CS341", "2027SP");
    EXPECT_EQ(alone.problem, P::UNMET_PREREQS);
    EXPECT_EQ(alone.courses, vector<string>({ "CS341L" }));
    vector<PlanEntry> plan = { { "e1", "CS341L", "2027SP" } };
    EXPECT_TRUE(check(plan, "CS341", "2027SP").ok());
}

// ---- moving ----

TEST(CheckPlacementTest, MovingIgnoresTheEntryItself) {
    vector<PlanEntry> plan = { { "e1", "MATH141", "2027SP" } };
    EXPECT_TRUE(check(plan, "MATH141", "2027FA", "e1").ok());   // not "already planned"
}

TEST(CheckPlacementTest, MovingAfterACourseThatNeedsItIsRefused) {
    vector<PlanEntry> plan = { { "e1", "CS210", "2027SP" }, { "e2", "CS310", "2027FA" } };
    Placement p = check(plan, "CS210", "2027FA", "e1");   // same term as CS310: too late
    EXPECT_EQ(p.problem, P::BREAKS_LATER);
    EXPECT_EQ(p.message, "planned courses need CS210 earlier");
    EXPECT_EQ(p.courses, vector<string>({ "CS310" }));
}

TEST(CheckPlacementTest, MovingBeforeItsOwnPrerequisiteIsRefused) {
    vector<PlanEntry> plan = { { "e1", "CS210", "2027SP" }, { "e2", "CS310", "2027FA" } };
    Placement p = check(plan, "CS310", "2027SP", "e2");
    EXPECT_EQ(p.problem, P::UNMET_PREREQS);
    EXPECT_EQ(p.courses, vector<string>({ "CS210" }));
}

TEST(CheckPlacementTest, MovingAwayFromACorequisitePartnerIsRefused) {
    vector<PlanEntry> plan = { { "e1", "CS341", "2027SP" }, { "e2", "CS341L", "2027SP" } };
    Placement p = check(plan, "CS341", "2027FA", "e1");   // CS341L would come before its co-requisite
    EXPECT_EQ(p.problem, P::BREAKS_LATER);
    EXPECT_EQ(p.courses, vector<string>({ "CS341L" }));
}

// ---- after a removal: allowed, but the later course reports what it now misses ----

TEST(UnmetPrereqsTest, EmptyWhileThePlanIsInOrder) {
    vector<PlanEntry> plan = { { "e1", "CS210", "2027SP" }, { "e2", "CS310", "2027FA" } };
    EXPECT_TRUE(unmetPrereqs(catalog(), student(), plan, plan[1]).empty());
    EXPECT_TRUE(unmetPrereqs(catalog(), student(), plan, plan[0]).empty());
}

TEST(UnmetPrereqsTest, NamesThePrerequisiteThatWasRemoved) {
    vector<PlanEntry> plan = { { "e2", "CS310", "2027FA" } };   // CS210 (e1) was just removed
    EXPECT_EQ(unmetPrereqs(catalog(), student(), plan, plan[0]), vector<string>({ "CS210" }));
}

TEST(UnmetPrereqsTest, NamesARemovedCorequisite) {
    vector<PlanEntry> plan = { { "e1", "CS341", "2027SP" } };   // CS341L was removed
    EXPECT_EQ(unmetPrereqs(catalog(), student(), plan, plan[0]), vector<string>({ "CS341L" }));
}

TEST(UnmetPrereqsTest, UnknownCourseReportsNothing) {
    vector<PlanEntry> plan = { { "e1", "CS999", "2027SP" } };
    EXPECT_TRUE(unmetPrereqs(catalog(), student(), plan, plan[0]).empty());
}

// ---- storage ----

class PlanStoreTest : public testing::Test {
protected:
    void SetUp() override { remove(path_.c_str()); }
    void TearDown() override { remove(path_.c_str()); }
    string path_ = testing::TempDir() + "advisor-test-plan.json";
};

TEST_F(PlanStoreTest, MissingFileIsAnEmptyPlan) {
    PlanStore store(path_);
    vector<string> errors;
    EXPECT_TRUE(store.load(errors));
    EXPECT_TRUE(errors.empty());
    EXPECT_TRUE(store.entries().empty());
}

TEST_F(PlanStoreTest, AddMoveRemoveAndReload) {
    PlanStore store(path_);
    PlanEntry a, b, moved;
    string error;
    ASSERT_TRUE(store.add("math 141", "2027SP", a, error)) << error;
    ASSERT_TRUE(store.add("CS420", "2027SP", b, error)) << error;
    EXPECT_EQ(a.id, "e1");
    EXPECT_EQ(a.courseCode, "MATH141");   // stored in canonical form
    EXPECT_EQ(b.id, "e2");

    ASSERT_TRUE(store.setTerm("e2", "2027FA", moved, error)) << error;
    EXPECT_EQ(moved.termId, "2027FA");
    ASSERT_TRUE(store.remove("e1", error)) << error;
    ASSERT_TRUE(store.find("e2"));
    EXPECT_FALSE(store.find("e1"));

    PlanStore reloaded(path_);   // a server restart
    vector<string> errors;
    ASSERT_TRUE(reloaded.load(errors));
    ASSERT_EQ(reloaded.entries().size(), 1u);
    EXPECT_EQ(reloaded.entries()[0].courseCode, "CS420");
    EXPECT_EQ(reloaded.entries()[0].termId, "2027FA");

    PlanEntry c;
    ASSERT_TRUE(reloaded.add("CS210", "2027SP", c, error));
    EXPECT_EQ(c.id, "e3");   // ids are never reused, even after e1 was removed
}

TEST_F(PlanStoreTest, UnknownIdLeavesThePlanAlone) {
    PlanStore store(path_);
    PlanEntry moved;
    string error;
    EXPECT_FALSE(store.setTerm("e9", "2027FA", moved, error));
    EXPECT_EQ(error, "unknown plan entry e9");
    error.clear();
    EXPECT_FALSE(store.remove("e9", error));
    EXPECT_EQ(error, "unknown plan entry e9");
}

TEST_F(PlanStoreTest, ClearDeletesTheFile) {
    PlanStore store(path_);
    PlanEntry a;
    string error;
    ASSERT_TRUE(store.add("CS420", "2027SP", a, error));
    ASSERT_TRUE(store.clear(error)) << error;
    EXPECT_TRUE(store.entries().empty());
    EXPECT_FALSE(ifstream(path_).good());
}

TEST_F(PlanStoreTest, DropTakenKeepsFailedAndUntakenCourses) {
    PlanStore store(path_);
    PlanEntry e;
    string error;
    ASSERT_TRUE(store.add("CS210", "2027SP", e, error));     // the student failed it: stays
    ASSERT_TRUE(store.add("CS220", "2027SP", e, error));     // in progress now: dropped
    ASSERT_TRUE(store.add("MATH141", "2027SP", e, error));   // never taken: stays
    vector<PlanEntry> dropped;
    ASSERT_TRUE(store.dropTaken(student(), dropped, error)) << error;
    ASSERT_EQ(dropped.size(), 1u);
    EXPECT_EQ(dropped[0].courseCode, "CS220");
    ASSERT_EQ(store.entries().size(), 2u);

    PlanStore reloaded(path_);   // the drop was saved
    vector<string> errors;
    ASSERT_TRUE(reloaded.load(errors));
    EXPECT_EQ(reloaded.entries().size(), 2u);
}

TEST_F(PlanStoreTest, MalformedFileIsReported) {
    ofstream(path_) << "{ \"entries\": ";
    PlanStore store(path_);
    vector<string> errors;
    EXPECT_FALSE(store.load(errors));
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_NE(errors[0].find("cannot read"), string::npos);
}

TEST(PlanJsonTest, MatchesContract) {
    vector<PlanEntry> entries = { { "e1", "CS436", "2027FA", false } };
    json j = planToJson(2, entries);
    EXPECT_EQ(j, json::parse(R"({ "nextId": 2, "entries": [
        { "id": "e1", "courseCode": "CS436", "termId": "2027FA", "isPlaceholder": false } ] })"));
    int nextId = 0;
    vector<PlanEntry> back = planEntriesFromJson(j, nextId);
    EXPECT_EQ(nextId, 2);
    ASSERT_EQ(back.size(), 1u);
    EXPECT_EQ(back[0].id, "e1");
    EXPECT_EQ(back[0].termId, "2027FA");
}
