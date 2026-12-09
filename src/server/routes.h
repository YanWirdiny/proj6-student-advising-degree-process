#pragma once
// Shared by the route files (routes_catalog.cpp, routes_student.cpp, routes_plan.cpp); not part of
// the server's public interface (app.h).
#include <string>
#include <httplib.h>
#include <nlohmann/json.hpp>
#include "app.h"
using namespace std;
using json = nlohmann::json;

inline void sendJson(httplib::Response& res, const json& body, int status = 200) {
    res.status = status;
    res.set_content(body.dump(), "application/json");
}

// The answer of every student and plan route before an audit is uploaded.
inline void sendNoAudit(httplib::Response& res) {
    sendJson(res, errorJson("no degree audit uploaded yet"), 404);
}

// Reads a string field from a JSON request body. False when the body is not JSON or the field is
// missing or not a string.
inline bool stringField(const string& body, const string& key, string& out) {
    json j = json::parse(body, nullptr, false);   // no exception: is_discarded() on bad JSON
    if (j.is_discarded() || !j.is_object() || !j.contains(key) || !j[key].is_string()) return false;
    out = j[key];
    return true;
}

// POST /api/plan/entries, PATCH and DELETE /api/plan/entries/:id (routes_plan.cpp).
void registerPlanRoutes(httplib::Server& server, const AppData& app, StudentStore& store, PlanStore& plan);

// After a new audit upload: planned courses it shows as taken leave the plan, then the courses it
// shows registered for a later term join it. Returns one note per change, for the upload's
// warnings ("CS430 is in your plan for Spring 2027: ...").
vector<string> planFollowsAudit(PlanStore& plan, const AuditData& audit, const string& currentTerm);
