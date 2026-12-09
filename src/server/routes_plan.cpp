// The plan routes (doc/data-contract.md, plan endpoints): add, move and remove a planned course.
// Every change is checked by checkPlacement (plan_rules.h) before PlanStore saves it. The check and
// the save are two steps: two requests at the very same moment could both pass the check. Fine
// for one local user.

#include "routes.h"
#include "plan_rules.h"
#include "terms.h"

using namespace std;

// A plan entry in the dashboard's PlanEntry shape. The group here comes from the course alone;
// the dashboard may show "elective" once the Advisor has placed it.
static json planEntryJson(const AppData& app, const AuditData& audit, const vector<PlanEntry>& plan,
                          const PlanEntry& e) {
    const Course* course = app.catalog.find(e.courseCode);
    return { { "id", e.id }, { "courseCode", e.courseCode }, { "termId", e.termId },
             { "status", "planned" }, { "isPlaceholder", e.isPlaceholder },
             { "group", course ? catalogGroup(*course) : "elective" },
             { "unmetPrereqs", unmetPrereqs(app.catalog, audit, plan, e) } };
}

// A refused placement as an HTTP answer: 400 bad term, 404 unknown course, 409 everything else.
static void sendRefusal(httplib::Response& res, const Placement& p) {
    json body = errorJson(p.message);
    int status = 409;
    switch (p.problem) {
        case PlacementProblem::INVALID_TERM:   status = 400; break;
        case PlacementProblem::UNKNOWN_COURSE: status = 404; break;
        case PlacementProblem::UNMET_PREREQS:  body["unmetPrereqs"] = p.courses; break;
        case PlacementProblem::BREAKS_LATER:   body["dependentCourses"] = p.courses; break;
        default: break;
    }
    sendJson(res, body, status);
}

// Ids of audit courses ("r:CS110:2023FA") are not plan entries: they cannot move or be removed.
static bool isAuditEntryId(const string& id) { return id.rfind("r:", 0) == 0; }

vector<string> planFollowsAudit(PlanStore& plan, const AuditData& audit, const string& now) {
    vector<string> notes;
    vector<PlanEntry> dropped, added;
    string error;
    if (!plan.dropTaken(auditThrough(audit, now), dropped, error) ||
        !plan.importRegistered(audit, now, added, error))
        notes.push_back("could not update your plan: " + error);
    for (const PlanEntry& e : dropped)
        notes.push_back(e.courseCode + " was removed from your plan: the audit shows it as taken");
    for (const PlanEntry& e : added)
        notes.push_back(e.courseCode + " is in your plan for " + termLabel(e.termId) +
                        ": the audit shows you registered for it");
    return notes;
}

void registerPlanRoutes(httplib::Server& server, const AppData& app, StudentStore& store, PlanStore& plan) {
    // { "courseCode": "CS436", "termId": "2027FA" } -> 201 PlanEntry
    server.Post("/api/plan/entries", [&app, &store, &plan](const httplib::Request& req, httplib::Response& res) {
        optional<AuditData> audit = store.get();
        if (!audit) return sendNoAudit(res);
        string code, term, error;
        if (!stringField(req.body, "courseCode", code) || !stringField(req.body, "termId", term))
            return sendJson(res, errorJson("the body must be JSON with courseCode and termId"), 400);

        const string now = currentTerm();
        const AuditData view = auditThrough(*audit, now);   // later registrations are plan entries
        Placement p = checkPlacement(app.catalog, view, plan.entries(), code, term, now);
        if (!p.ok()) return sendRefusal(res, p);
        PlanEntry added;
        if (!plan.add(code, term, added, error)) return sendJson(res, errorJson(error), 500);
        sendJson(res, planEntryJson(app, view, plan.entries(), added), 201);
    });

    // { "termId": "2028SP" } -> 200 PlanEntry
    server.Patch(R"(/api/plan/entries/([^/]+))", [&app, &store, &plan](const httplib::Request& req,
                                                                         httplib::Response& res) {
        optional<AuditData> audit = store.get();
        if (!audit) return sendNoAudit(res);
        const string id = req.matches[1];
        if (isAuditEntryId(id))
            return sendJson(res, errorJson("only planned courses can be moved"), 409);
        optional<PlanEntry> entry = plan.find(id);
        if (!entry) return sendJson(res, errorJson("unknown plan entry " + id), 404);
        string term, error;
        if (!stringField(req.body, "termId", term))
            return sendJson(res, errorJson("the body must be JSON with termId"), 400);

        const string now = currentTerm();
        const AuditData view = auditThrough(*audit, now);
        Placement p = checkPlacement(app.catalog, view, plan.entries(), entry->courseCode, term, now, id);
        if (!p.ok()) return sendRefusal(res, p);
        PlanEntry moved;
        if (!plan.setTerm(id, term, moved, error)) return sendJson(res, errorJson(error), 500);
        sendJson(res, planEntryJson(app, view, plan.entries(), moved));
    });

    // -> 204. Allowed even when a later planned course needs this one: the dashboard then lists
    //    the missing course in that course's unmetPrereqs, and the page warns.
    server.Delete(R"(/api/plan/entries/([^/]+))", [&store, &plan](const httplib::Request& req,
                                                                    httplib::Response& res) {
        if (!store.get()) return sendNoAudit(res);
        const string id = req.matches[1];
        if (isAuditEntryId(id))
            return sendJson(res, errorJson("only planned courses can be removed"), 409);
        if (!plan.find(id)) return sendJson(res, errorJson("unknown plan entry " + id), 404);
        string error;
        if (!plan.remove(id, error)) return sendJson(res, errorJson(error), 500);
        res.status = 204;
    });
}
