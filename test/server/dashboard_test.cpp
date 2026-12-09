#include <gtest/gtest.h>
#include <fstream>
#include <sstream>
#include "dashboard.h"

using namespace std;

static const AppData& realApp() {
    static const AppData app = loadAppData(CATALOG_DIR);
    return app;
}

static const AuditData& pseudoAudit() {
    static const AuditData audit = [] {
        ifstream in(string(PROJECT_DIR) + "/test/fixtures/pseudo-audit_1.txt");
        stringstream text;
        text << in.rdbuf();
        return parseAuditText(text.str());
    }();
    return audit;
}

static json dashboard() { return dashboardJson(realApp(), pseudoAudit(), "2026FA"); }

static const json& group(const json& body, const string& id) {
    for (const json& g : body["requirements"]) if (g["id"] == id) return g;
    throw runtime_error("no group " + id);
}

// ---- helpers ----

TEST(DisplayNameTest, LastCommaFirst) {
    DisplayName n = displayName("Baptiste, Nadia R");
    EXPECT_EQ(n.first, "Nadia");
    EXPECT_EQ(n.full, "Nadia R Baptiste");
    EXPECT_EQ(n.initials, "NB");
}

TEST(DisplayNameTest, NoComma) {
    DisplayName n = displayName("Cher");
    EXPECT_EQ(n.first, "Cher");
    EXPECT_EQ(n.full, "Cher");
    EXPECT_EQ(n.initials, "C");
}

TEST(ExpectedGraduationTest, PushedByRemainingCredits) {
    AuditData a;
    a.records.push_back({ "CS110", "2026FA", "", 4, CourseStatus::IN_PROGRESS, CourseSource::UMB });
    EXPECT_EQ(expectedGraduation(a, 0), "2026FA");
    EXPECT_EQ(expectedGraduation(a, 15), "2027SP");    // one more term
    EXPECT_EQ(expectedGraduation(a, 16), "2027FA");    // 16 credits need two terms at 15
    EXPECT_EQ(expectedGraduation(AuditData{}, 30), "");
}

// ---- the pseudo-audit ----

TEST(DashboardJsonTest, Summary) {
    json s = dashboard()["summary"];
    EXPECT_EQ(s["student"]["name"], "Nadia R Baptiste");
    EXPECT_EQ(s["student"]["firstName"], "Nadia");
    EXPECT_EQ(s["student"]["initials"], "NB");
    EXPECT_EQ(s["student"]["program"], "Computer Science, B.S.");
    EXPECT_EQ(s["student"]["standing"], "Senior");
    EXPECT_EQ(s["student"]["expectedGrad"], "Spring 2027");   // 103 + 15 now: 2 credits left, one more term
    EXPECT_EQ(s["creditsEarned"], 103.0);
    EXPECT_EQ(s["creditsInProgress"], 15.0);   // Fall 2026 only; Spring 2027 registrations belong to the plan
    EXPECT_EQ(s["creditsRequired"], 120.0);
    EXPECT_NEAR(s["gpa"].get<double>(), 213.70 / 58.0, 1e-9);
    EXPECT_GT(s["requirementsLeft"].get<int>(), 0);
    EXPECT_GT(s["inProgressCount"].get<int>(), 0);
}

TEST(DashboardJsonTest, Terms) {
    json terms = dashboard()["terms"];
    vector<string> ids;
    for (const json& t : terms) ids.push_back(t["id"]);
    EXPECT_EQ(ids, (vector<string>{ "2023SP", "2023SU", "2023FA", "2024SP", "2024FA", "2025SP",
                                    "2025FA", "2026SP", "2026FA", "2027SP",
                                    "2027FA" }));   // spare term after graduation, to move courses into
    EXPECT_EQ(terms[0]["label"], "Spring 2023");
    EXPECT_EQ(terms[0]["year"], 1);
    EXPECT_EQ(terms[0]["academicYear"], "2022–23");
    EXPECT_EQ(terms[2]["year"], 2);                 // 2023FA starts the next academic year
    EXPECT_EQ(terms[2]["academicYear"], "2023–24");
    int current = 0;
    for (const json& t : terms) current += t["isCurrent"].get<bool>();
    EXPECT_EQ(current, 1);
    EXPECT_TRUE(terms[8]["isCurrent"]);             // 2026FA
}

TEST(DashboardJsonTest, PlanHasEveryCourseInItsTerm) {
    json body = dashboard();
    json plan = body["plan"];
    EXPECT_EQ(plan.size(), 36u);   // 39 audit records minus the 3 registered for Spring 2027 (no plan given)
    bool sawCs110 = false;
    for (const json& e : plan) {
        EXPECT_TRUE(body["courses"].contains(e["courseCode"])) << e["courseCode"];
        if (e["courseCode"] == "CS110") {
            sawCs110 = true;
            EXPECT_EQ(e["termId"], "2023FA");
            EXPECT_EQ(e["status"], "done");
            EXPECT_EQ(e["group"], "cs");
            EXPECT_EQ(e["id"], "r:CS110:2023FA");
        }
        if (e["courseCode"] == "CS451") EXPECT_EQ(e["status"], "in_progress");
        if (e["courseCode"] == "CS430") EXPECT_EQ(e["group"], "elective");
        if (e["courseCode"] == "PHYSIC113") EXPECT_EQ(e["group"], "math_science");
    }
    EXPECT_TRUE(sawCs110);
}

// ---- with a plan (data/plan.json) ----

// CS436 needs CS310 (done 2025SP) and CS430 (in progress 2027SP): fine in Fall 2027.
static json dashboardWithPlan(const vector<PlanEntry>& plan) {
    return dashboardJson(realApp(), pseudoAudit(), "2026FA", plan);
}

static const json* planEntry(const json& body, const string& code) {
    for (const json& e : body["plan"]) if (e["courseCode"] == code) return &e;
    return nullptr;
}

TEST(DashboardPlanTest, PlannedCourseAppearsAfterTheAuditCourses) {
    // As after an upload: the Spring 2027 registrations (CS430 among them) are plan entries.
    vector<PlanEntry> plan = { { "e1", "ART104L", "2027SP" }, { "e2", "CS430", "2027SP" },
                               { "e3", "CS438", "2027SP" }, { "e4", "CS436", "2027FA" } };
    json body = dashboardWithPlan(plan);
    ASSERT_EQ(body["plan"].size(), 40u);   // 36 from the audit up to now + 4 planned
    const json& last = body["plan"].back();
    EXPECT_EQ(last["id"], "e4");
    EXPECT_EQ(last["courseCode"], "CS436");
    EXPECT_EQ(last["termId"], "2027FA");
    EXPECT_EQ(last["status"], "planned");
    EXPECT_EQ(last["isPlaceholder"], false);
    EXPECT_EQ(last["unmetPrereqs"], json::array());
    EXPECT_TRUE(body["courses"].contains("CS436"));   // its details, for the tree and the edges
}

TEST(DashboardPlanTest, EveryEntryHasUnmetPrereqs) {
    for (const json& e : dashboard()["plan"]) {
        ASSERT_TRUE(e.contains("unmetPrereqs")) << e["id"];
        EXPECT_EQ(e["unmetPrereqs"], json::array()) << e["id"];   // audit courses: always empty
    }
}

TEST(DashboardPlanTest, ReportsAPrerequisiteThatIsNoLongerInTime) {
    // CS430 is in progress in Spring 2027, the same term: not before it (e.g. an earlier planned
    // CS430 was removed). The dashboard still shows the course and says what it misses.
    json body = dashboardWithPlan({ { "e1", "CS436", "2027SP" } });
    const json* e = planEntry(body, "CS436");
    ASSERT_TRUE(e);
    EXPECT_EQ((*e)["unmetPrereqs"], json({ "CS430" }));
}

TEST(DashboardPlanTest, TermsReachThePlanPlusOneSpareTerm) {
    // Keep each body in a variable: a range-for over dashboardWithPlan(...)["terms"] would read a
    // destroyed temporary (only the outermost temporary lives for the whole loop).
    json fall = dashboardWithPlan({ { "e1", "CS436", "2027FA" } });
    vector<string> ids;
    for (const json& t : fall["terms"]) ids.push_back(t["id"]);
    ASSERT_GE(ids.size(), 2u);
    EXPECT_EQ(ids[ids.size() - 2], "2027FA");   // the planned term
    EXPECT_EQ(ids.back(), "2028SP");            // spare

    json summer = dashboardWithPlan({ { "e1", "CS436", "2027SU" } });
    ids.clear();
    for (const json& t : summer["terms"]) ids.push_back(t["id"]);
    EXPECT_NE(find(ids.begin(), ids.end(), "2027SU"), ids.end());   // a planned summer gets a column
    EXPECT_EQ(ids.back(), "2027FA");
}

TEST(DashboardPlanTest, GraduationIsNoEarlierThanTheLastPlannedTerm) {
    EXPECT_EQ(dashboardWithPlan({ { "e1", "CS436", "2027FA" } })["summary"]["student"]["expectedGrad"], "Fall 2027");
}

TEST(DashboardPlanTest, AdvisorCountsPlannedCourses) {
    AuditData a;   // only CS110 and MATH140 done: CS210 is still a remaining core course
    a.info.name = "Doe, Jane";
    a.records = {
        { "CS110",   "2025FA", "A", 4, CourseStatus::COMPLETED, CourseSource::UMB },
        { "MATH140", "2025FA", "A", 4, CourseStatus::COMPLETED, CourseSource::UMB },
    };
    auto statusOf = [](const json& body, const string& code) {
        for (const json& g : body["requirements"])
            for (const json& i : g["items"]) if (i["code"] == code) return i["status"].get<string>();
        return string("missing");
    };
    EXPECT_EQ(statusOf(dashboardJson(realApp(), a, "2026FA"), "CS210"), "remaining");
    json planned = dashboardJson(realApp(), a, "2026FA", { { "e1", "CS210", "2027SP" } });
    EXPECT_EQ(statusOf(planned, "CS210"), "planned");
    const json* e = planEntry(planned, "CS210");
    ASSERT_TRUE(e);
    EXPECT_EQ((*e)["group"], "cs");
}

TEST(DashboardJsonTest, CoursesOutsideTheCatalogUseAuditTitles) {
    json courses = dashboard()["courses"];
    ASSERT_TRUE(courses.contains("CS8101"));   // transfer equivalent
    EXPECT_EQ(courses["CS8101"]["title"], "INTRO TO COMPUTER SCI/OOP");
    EXPECT_EQ(courses["CS8101"]["credits"], 4.0);
    EXPECT_EQ(courses["CS310"]["title"], "Advanced Data Structures and Algorithms");   // catalog wins
}

TEST(DashboardJsonTest, Requirements) {
    json body = dashboard();
    ASSERT_EQ(body["requirements"].size(), 4u);
    const json& cs = group(body, "cs");
    EXPECT_EQ(cs["name"], "Major Core (CS)");
    EXPECT_EQ(cs["total"], 13);
    EXPECT_EQ(cs["done"], 10);   // all core except CS410, CS449, CS451 (in progress)
    const json& gen = group(body, "gen_ed");
    bool sawWp = false;
    for (const json& i : gen["items"])
        if (i["code"] == "WP") { sawWp = true; EXPECT_EQ(i["status"], "done"); EXPECT_TRUE(i["auditOnly"]); }
    EXPECT_TRUE(sawWp);
    EXPECT_EQ(body["version"]["id"], "cs_bs_2023");
}

// ---- requirement explanations ----

static const json& requirementItem(
    const json& body,
    const string& groupId,
    const string& code
) {
    for (const json& item : group(body, groupId).at("items")) {
        if (item.at("code") == code) {
            return item;
        }
    }

    throw runtime_error("no requirement " + code + " in " + groupId);
}

TEST(DashboardExplanationTest, EveryItemIncludesExplanationFields) {
    const json body = dashboard();

    ASSERT_TRUE(body.at("requirements").is_array());
    ASSERT_FALSE(body.at("requirements").empty());

    for (const json& g : body.at("requirements")) {
        for (const json& item : g.at("items")) {
            SCOPED_TRACE(item.at("code").get<string>());

            ASSERT_TRUE(item.contains("explanation"));
            EXPECT_TRUE(item.at("explanation").is_string());

            ASSERT_TRUE(item.contains("evidenceCourseCodes"));
            ASSERT_TRUE(item.at("evidenceCourseCodes").is_array());

            for (const json& code : item.at("evidenceCourseCodes")) {
                EXPECT_TRUE(code.is_string());
            }

            ASSERT_TRUE(item.contains("reviewReasons"));
            ASSERT_TRUE(item.at("reviewReasons").is_array());

            for (const json& reason : item.at("reviewReasons")) {
                EXPECT_TRUE(reason.is_string());
            }
        }
    }
}

TEST(DashboardExplanationTest, CompletedCourseIncludesEvidence) {
    const json body = dashboard();
    const json& item = requirementItem(body, "cs", "CS110");

    EXPECT_EQ(item.at("status"), "done");
    EXPECT_EQ(item.at("credits"), 4.0);

    EXPECT_FALSE(item.at("explanation").get<string>().empty());
    EXPECT_EQ(
        item.at("evidenceCourseCodes"),
        json::array({"CS110"})
    );
    EXPECT_TRUE(item.at("reviewReasons").empty());
}

TEST(DashboardExplanationTest, MissingAuditVerdictIncludesReviewReason) {
    // Copy the fixture so other tests keep their original input.
    AuditData audit = pseudoAudit();

    // Writing Proficiency has no standing-based waiver.
    audit.slotStatus.erase("WP");

    const json body = dashboardJson(realApp(), audit, "2026FA");
    const json& item = requirementItem(body, "gen_ed", "WP");

    EXPECT_TRUE(item.at("auditOnly").get<bool>());
    EXPECT_EQ(item.at("status"), "remaining");
    EXPECT_FALSE(item.at("explanation").get<string>().empty());

    ASSERT_TRUE(item.at("reviewReasons").is_array());
    EXPECT_FALSE(item.at("reviewReasons").empty());
    EXPECT_TRUE(item.at("evidenceCourseCodes").empty());
}

TEST(DashboardExplanationTest, ExplicitRemainingVerdictNeedsNoReview) {
    AuditData audit = pseudoAudit();
    audit.slotStatus["WP"] = ReqStatus::REMAINING;

    const json body = dashboardJson(realApp(), audit, "2026FA");
    const json& item = requirementItem(body, "gen_ed", "WP");

    EXPECT_EQ(item.at("status"), "remaining");
    EXPECT_FALSE(item.at("explanation").get<string>().empty());
    EXPECT_TRUE(item.at("reviewReasons").empty());
}

TEST(DashboardExplanationTest, WaiverHasExplanationWithoutReviewReason) {
    AuditData audit = pseudoAudit();
    audit.slotStatus.erase("FYS");

    const json body = dashboardJson(realApp(), audit, "2026FA");
    const json& item = requirementItem(body, "gen_ed", "FYS");

    EXPECT_EQ(item.at("status"), "done");
    EXPECT_NE(
        item.at("explanation").get<string>().find("Waived"),
        string::npos
    );
    EXPECT_TRUE(item.at("reviewReasons").empty());
    EXPECT_TRUE(item.at("evidenceCourseCodes").empty());
}

TEST(DashboardExplanationTest, SummaryMatchesReviewItemCount) {
    AuditData audit = pseudoAudit();
    audit.slotStatus.erase("WP");

    const json body = dashboardJson(realApp(), audit, "2026FA");

    int reviewCount = 0;
    for (const json& g : body.at("requirements")) {
        for (const json& item : g.at("items")) {
            if (!item.at("reviewReasons").empty()) {
                ++reviewCount;
            }
        }
    }

    ASSERT_GT(reviewCount, 0);
    EXPECT_EQ(
        body.at("summary").at("needsReviewCount").get<int>(),
        reviewCount
    );
}
// ---- registrations for a later term (the pseudo-audit: ART104L, CS430, CS438 in Spring 2027) ----

// The plan right after uploading the pseudo-audit: its Spring 2027 registrations imported.
static vector<PlanEntry> importedPlan() {
    return { { "e1", "ART104L", "2027SP" }, { "e2", "CS430", "2027SP" }, { "e3", "CS438", "2027SP" } };
}

TEST(DashboardRegistrationTest, FutureRegistrationsAreNotShownFromTheAudit) {
    json body = dashboard();   // no plan
    for (const json& e : body["plan"]) EXPECT_NE(e["termId"], "2027SP") << e["courseCode"];
}

TEST(DashboardRegistrationTest, ImportedRegistrationsArePlannedCourses) {
    json body = dashboardWithPlan(importedPlan());
    ASSERT_EQ(body["plan"].size(), 39u);
    for (const string code : { "ART104L", "CS430", "CS438" }) {
        const json* e = planEntry(body, code);
        ASSERT_TRUE(e) << code;
        EXPECT_EQ((*e)["status"], "planned") << code;
        EXPECT_EQ((*e)["termId"], "2027SP") << code;
        ASSERT_TRUE(body["courses"].contains(code)) << code;
    }
    EXPECT_EQ(body["courses"]["ART104L"]["title"], "Introduction to East Asian Art");   // from the catalog
    EXPECT_EQ(body["summary"]["creditsInProgress"], 15.0);
    EXPECT_EQ(body["summary"]["student"]["expectedGrad"], "Spring 2027");
}

TEST(DashboardRegistrationTest, RemovedRegistrationStaysRemoved) {
    vector<PlanEntry> plan = importedPlan();
    plan.erase(plan.begin() + 1);   // the student removed CS430
    json body = dashboardWithPlan(plan);
    EXPECT_FALSE(planEntry(body, "CS430"));   // not brought back from the audit
}

TEST(DashboardRegistrationTest, PlannedCourseNowTakenIsShownOnceFromTheAudit) {
    // Time passed: Spring 2027 is now. The audit's in-progress CS430 takes over the plan entry.
    json body = dashboardJson(realApp(), pseudoAudit(), "2027SP", importedPlan());
    int count = 0;
    for (const json& e : body["plan"])
        if (e["courseCode"] == "CS430") { ++count; EXPECT_EQ(e["status"], "in_progress"); }
    EXPECT_EQ(count, 1);
}

TEST(DashboardRegistrationTest, RegistrationOutsideTheCatalogIsDescribedFromTheAudit) {
    AuditData a;   // XYZ101 is not in the catalog
    a.info.name = "Doe, Jane";
    a.records = { { "CS110", "2025FA", "A", 4, CourseStatus::COMPLETED, CourseSource::UMB },
                  { "XYZ101", "2027SP", "", 4, CourseStatus::IN_PROGRESS, CourseSource::UMB } };
    a.titles["XYZ101"] = "Special Topics";
    json body = dashboardJson(realApp(), a, "2026FA", { { "e1", "XYZ101", "2027SP" } });
    ASSERT_TRUE(body["courses"].contains("XYZ101"));
    EXPECT_EQ(body["courses"]["XYZ101"]["title"], "Special Topics");
    EXPECT_EQ(body["courses"]["XYZ101"]["credits"], 4.0);
    const json* e = planEntry(body, "XYZ101");
    ASSERT_TRUE(e);
    EXPECT_EQ((*e)["status"], "planned");
}
