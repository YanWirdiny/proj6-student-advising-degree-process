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
    EXPECT_EQ(s["student"]["expectedGrad"], "Spring 2027");   // 103 + 24 in progress >= 120
    EXPECT_EQ(s["creditsEarned"], 103.0);
    EXPECT_EQ(s["creditsInProgress"], 24.0);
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
                                    "2025FA", "2026SP", "2026FA", "2027SP" }));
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
    EXPECT_EQ(plan.size(), 39u);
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