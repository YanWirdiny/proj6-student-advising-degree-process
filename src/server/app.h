#pragma once
#include <string>
#include <vector>
#include <httplib.h>
#include <nlohmann/json.hpp>
#include "courses.h"
#include "plan_store.h"
#include "student_store.h"
#include "types.h"
using namespace std;
using json = nlohmann::json;

// The advisor server's public interface: the data it loads at startup, the JSON bodies of the API
// (doc/data-contract.md), and the functions that attach the routes. Where things live:
//   app.cpp             loading and JSON bodies
//   routes_catalog.cpp  registerRoutes: health, search, one course, JSON errors
//   routes_student.cpp  registerStudentRoutes: the audit, /api/me, the dashboard
//   routes_plan.cpp     the plan entries (attached by registerStudentRoutes)

// Everything the server loads once at startup. Read-only while serving.
struct AppData {
    Courses                  catalog;
    vector<GenEdRequirement> genEd;
    vector<DistributionRule> distributionRules;
    MajorRules               majorRules;
    vector<string>           dataErrors;   // every problem found while loading (see doc/data-contract.md)
};

// Loads the data files from `dataDir` (the folder that holds cs_courses.json,
// gen_ed_requirements.json, course_details.json and major_requirements.json) in the order
// the contract defines.
AppData loadAppData(const string& dataDir);

// Response bodies, kept as plain functions so tests can check them without HTTP.
json healthJson(const AppData& app);
json errorJson(const string& message);

// A catalog course in the API's shape (doc/data-contract.md, Course). Unknown credits -> null.
json courseJson(const Course& course);

// Requirement group of a course for search filters. Until the Advisor exists this is derived
// from the course alone: CS -> "cs", MATH/PHYSIC -> "math_science", anything else -> "gen_ed".
// "elective" depends on the student's plan and is never returned here.
string catalogGroup(const Course& course);

// Query parameters of GET /api/courses after validation.
struct SearchParams {
    string q;
    string group;     // "" = any
    string subject;   // "" = any, compared case-insensitively
    int    limit = 20;
};

// Reads and validates the parameters. Returns "" when valid, otherwise the error message
// for a 400 response. `term` and `open` are accepted and ignored (no offering data yet).
string parseSearchParams(const httplib::Request& req, SearchParams& out);

// { "total": N, "results": [ { "course": Course, "satisfies": null }, ... ] }
json searchJson(const AppData& app, const SearchParams& params);

// Attaches the catalog routes (GET /api/health, /api/courses, /api/courses/:code) and turns any
// /api error without a body into the contract's JSON error. `app` must outlive the server.
void registerRoutes(httplib::Server& server, const AppData& app);

// ---- the current student (degree-audit upload) ----

// Largest accepted upload. Degree audits are a few hundred KB.
constexpr size_t kMaxAuditBytes = 5 * 1024 * 1024;

// GET /api/me body: the parsed audit, what the backend computes from it, and every warning
// (parser guesses + mismatches with the audit's own totals).
json meJson(const AuditData& audit);

// The term in session today ("2026FA"), from the local clock.
string currentTerm();

// Attaches POST /api/me/audit, GET /api/me, DELETE /api/me/audit, GET /api/me/dashboard and the
// plan routes POST /api/plan/entries, PATCH and DELETE /api/plan/entries/:id.
// Deleting the audit also clears the plan; a new upload drops planned courses it shows as taken.
// `app`, `store` and `plan` must outlive the server.
void registerStudentRoutes(httplib::Server& server, const AppData& app, StudentStore& store, PlanStore& plan);
