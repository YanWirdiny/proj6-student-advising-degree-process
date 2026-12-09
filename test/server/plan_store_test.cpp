#include <gtest/gtest.h>
#include <cstdio>
#include <fstream>
#include "plan_fixtures.h"
#include "plan_store.h"

using namespace std;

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

// ---- registrations for a later term ----

TEST_F(PlanStoreTest, ImportRegisteredAddsLaterTermsOnly) {
    PlanStore store(path_);
    vector<PlanEntry> added;
    string error;
    ASSERT_TRUE(store.importRegistered(registered(), kNow, added, error)) << error;
    ASSERT_EQ(added.size(), 2u);   // not CS220 (now), not the completed courses
    EXPECT_EQ(added[0].courseCode, "CS310");
    EXPECT_EQ(added[1].courseCode, "ART104L");
    EXPECT_EQ(added[1].termId, "2027SP");

    added.clear();   // importing the same audit again changes nothing
    ASSERT_TRUE(store.importRegistered(registered(), kNow, added, error));
    EXPECT_TRUE(added.empty());
    EXPECT_EQ(store.entries().size(), 2u);
}

TEST_F(PlanStoreTest, ImportRegisteredMovesAPlannedCourseToItsRegisteredTerm) {
    PlanStore store(path_);
    PlanEntry e;
    string error;
    ASSERT_TRUE(store.add("CS310", "2028SP", e, error));
    vector<PlanEntry> added;
    ASSERT_TRUE(store.importRegistered(registered(), kNow, added, error));
    ASSERT_EQ(store.find("e1")->termId, "2027SP");   // the registration wins
    EXPECT_EQ(store.entries().size(), 2u);           // CS310 moved, ART104L added
}
