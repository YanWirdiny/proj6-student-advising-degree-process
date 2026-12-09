#include <gtest/gtest.h>
#include "plan_fixtures.h"

using namespace std;
using P = PlacementProblem;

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

// ---- registrations for a later term ----

TEST(AuditThroughTest, LeavesOutRegistrationsForLaterTerms) {
    AuditData view = auditThrough(registered(), kNow);
    vector<string> codes;
    for (const CourseRecord& r : view.records) codes.push_back(r.code);
    EXPECT_EQ(codes, (vector<string>{ "CS110", "MATH140", "CS240", "CS210", "CS220" }));   // CS220: now, kept
}

TEST(AuditThroughTest, RegistrationsDoNotBlockPlanning) {
    // CS310 is registered for Spring 2027, but the plan owns that term: planning it is allowed.
    vector<PlanEntry> plan = { { "e1", "CS210", "2027SP" } };
    Placement p = checkPlacement(catalog(), auditThrough(registered(), kNow), plan, "CS310", "2027FA", kNow);
    EXPECT_TRUE(p.ok()) << p.message;
}
