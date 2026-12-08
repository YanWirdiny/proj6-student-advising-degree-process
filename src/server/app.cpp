#include "app.h"
#include <algorithm>
#include <cctype>
#include <ctime>
#include <set>
#include "catalog_loader.h"
#include "course_code.h"
#include "dashboard.h"
#include "pdf_text.h"
#include "terms.h"

using namespace std;

AppData loadAppData(const string& dataDir) {
    AppData app;
    string cs      = dataDir + "/cs_courses.json";
    string genEd   = dataDir + "/gen_ed_requirements.json";
    string details = dataDir + "/course_details.json";

    loadCourses(cs, genEd, app.catalog, app.dataErrors);
    loadCourseDetails(details, app.catalog, app.dataErrors);
    checkCourseReferences(app.catalog, app.dataErrors);
    app.genEd             = loadGenEd(genEd, app.dataErrors);
    app.distributionRules = loadDistributionRules(genEd, app.dataErrors);
    checkLinks(app.catalog, app.genEd, app.dataErrors);
    loadMajorRules(dataDir + "/major_requirements.json", app.majorRules, app.dataErrors);
    checkMajorReferences(app.catalog, app.majorRules, app.dataErrors);
    return app;
}

json healthJson(const AppData& app) {
    return {
        { "status",     "ok" },
        { "courses",    app.catalog.size() },
        { "dataErrors", app.dataErrors },
    };
}

json errorJson(const string& message) {
    return { { "error", message } };
}

static string categoryName(CourseCategory category) {
    switch (category) {
        case CourseCategory::CS:           return "CS";
        case CourseCategory::GEN_ED:       return "GEN_ED";
        case CourseCategory::DISTRIBUTION: return "DISTRIBUTION";
    }
    return "GEN_ED";
}

json courseJson(const Course& course) {
    return {
        { "code",    course.code },
        { "title",   course.name },
        { "credits", course.credits > 0 ? json(course.credits) : json(nullptr) },
        { "kind",    categoryName(course.category) },
        { "area",    course.distArea },
        { "prereqs", course.prereqs },
        { "coreqs",  course.coreqs },
        { "note",    course.note },
    };
}

string catalogGroup(const Course& course) {
    if (course.category == CourseCategory::CS) return "cs";
    string subject = subjectOf(course.code);
    if (subject == "MATH" || subject == "PHYSIC") return "math_science";
    return "gen_ed";
}

static string upper(string s) {
    for (char& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

string parseSearchParams(const httplib::Request& req, SearchParams& out) {
    out = SearchParams{};
    out.q       = req.get_param_value("q");
    out.group   = req.get_param_value("group");
    out.subject = upper(req.get_param_value("subject"));

    static const set<string> kGroups = { "cs", "math_science", "gen_ed", "elective" };
    if (!out.group.empty() && !kGroups.count(out.group))
        return "group must be one of cs, math_science, gen_ed, elective";

    if (req.has_param("limit")) {
        const string text = req.get_param_value("limit");
        size_t used = 0;
        int limit = 0;
        try { limit = stoi(text, &used); } catch (const exception&) { used = 0; }
        if (used == 0 || used != text.size() || limit < 1)
            return "limit must be a whole number of at least 1";
        out.limit = min(limit, 100);
    }
    return "";
}

json searchJson(const AppData& app, const SearchParams& params) {
    json results = json::array();
    int  total   = 0;
    for (const Course& course : app.catalog.search(params.q)) {
        if (!params.subject.empty() && subjectOf(course.code) != params.subject) continue;
        if (!params.group.empty()   && catalogGroup(course) != params.group)     continue;
        ++total;
        if (static_cast<int>(results.size()) < params.limit)
            results.push_back({ { "course", courseJson(course) }, { "satisfies", nullptr } });
    }
    return { { "total", total }, { "results", results } };
}

static void sendJson(httplib::Response& res, const json& body, int status = 200) {
    res.status = status;
    res.set_content(body.dump(), "application/json");
}

void registerRoutes(httplib::Server& server, const AppData& app) {
    server.Get("/api/health", [&app](const httplib::Request&, httplib::Response& res) {
        sendJson(res, healthJson(app));
    });

    server.Get("/api/courses", [&app](const httplib::Request& req, httplib::Response& res) {
        SearchParams params;
        string problem = parseSearchParams(req, params);
        if (!problem.empty()) return sendJson(res, errorJson(problem), 400);
        sendJson(res, searchJson(app, params));
    });

    // The code may be written any way normalizeCode accepts: /api/courses/cs%20310 works.
    server.Get(R"(/api/courses/([^/]+))", [&app](const httplib::Request& req, httplib::Response& res) {
        const string code   = req.matches[1];
        const Course* course = app.catalog.find(code);
        if (!course) return sendJson(res, errorJson("unknown course " + code), 404);
        sendJson(res, { { "course", courseJson(*course) }, { "satisfies", nullptr } });
    });

    // Any /api error without a body gets the contract's JSON error instead of an HTML page.
    // Routes that answer with their own message ("unknown course") already have a body: keep it.
    server.set_error_handler([](const httplib::Request& req, httplib::Response& res) {
        if (req.path.rfind("/api/", 0) != 0 || !res.body.empty()) return;
        if (res.status == 404)
            sendJson(res, errorJson("no such endpoint: " + req.method + " " + req.path), 404);
        else if (res.status == 413)
            sendJson(res, errorJson("the file is too large (max 5 MB)"), 413);
    });
}

static string standingName(ClassStanding s) {
    switch (s) {
        case ClassStanding::FRESHMAN:  return "Freshman";
        case ClassStanding::SOPHOMORE: return "Sophomore";
        case ClassStanding::JUNIOR:    return "Junior";
        case ClassStanding::SENIOR:    return "Senior";
    }
    return "";
}

static json orNull(double value) { return value < 0 ? json(nullptr) : json(value); }

json meJson(const AuditData& audit) {
    vector<string> warnings = audit.warnings;
    Student student = buildStudent(audit, warnings);
    for (const string& m : crossCheck(student, audit)) warnings.push_back(m);

    json records = json::array();
    for (const CourseRecord& r : audit.records) {
        auto title = audit.titles.find(r.code);
        records.push_back({
            { "code", r.code }, { "term", r.term }, { "termLabel", termLabel(r.term) },
            { "credits", r.credits }, { "grade", r.grade },
            { "status", r.status == CourseStatus::COMPLETED ? "done" : "in_progress" },
            { "source", r.source == CourseSource::TRANSFER ? "TRANSFER" : r.source == CourseSource::AP ? "AP" : "UMB" },
            { "title", title == audit.titles.end() ? "" : title->second },
        });
    }
    json requirements = json::array();
    for (const AuditRequirement& q : audit.requirements)
        requirements.push_back({ { "title", q.title }, { "status", statusName(q.status) } });

    return {
        { "student", {
            { "name", audit.info.name }, { "schoolId", audit.info.schoolId }, { "major", audit.info.major },
            { "programCode", audit.programCode },
            { "catalogYear", audit.info.catalogYear }, { "catalogYearLabel", termLabel(audit.info.catalogYear) },
            { "entryTerm", audit.info.entryTerm }, { "standing", standingName(student.standing()) } } },
        { "totals", {
            { "creditsEarned", student.creditsCompleted() }, { "creditsInProgress", student.creditsInProgress() },
            { "gpa", orNull(student.gpa()) },
            { "reported", { { "creditsEarned", orNull(audit.reportedEarned) },
                            { "creditsInProgress", orNull(audit.reportedInProgress) },
                            { "gpa", orNull(audit.reportedGpa) } } } } },
        { "records", records },
        { "requirements", requirements },
        { "warnings", warnings },
    };
}

string currentTerm() {
    time_t now = time(nullptr);
    tm local{};
    localtime_r(&now, &local);
    return termForDate(local.tm_year + 1900, local.tm_mon + 1);
}

// ---- plan routes: helpers ----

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

// Reads a string field from a JSON request body. False when the body is not JSON or the field is
// missing or not a string.
static bool stringField(const string& body, const string& key, string& out) {
    json j = json::parse(body, nullptr, false);   // no exception: is_discarded() on bad JSON
    if (j.is_discarded() || !j.is_object() || !j.contains(key) || !j[key].is_string()) return false;
    out = j[key];
    return true;
}

// Ids of audit courses ("r:CS110:2023FA") are not plan entries: they cannot move or be removed.
static bool isAuditEntryId(const string& id) { return id.rfind("r:", 0) == 0; }

void registerStudentRoutes(httplib::Server& server, const AppData& app, StudentStore& store, PlanStore& plan) {
    server.set_payload_max_length(kMaxAuditBytes);

    // Body: the PDF itself (Content-Type: application/pdf). Never stored; only the parse is kept.
    server.Post("/api/me/audit", [&store, &plan](const httplib::Request& req, httplib::Response& res) {
        if (!looksLikePdf(req.body))
            return sendJson(res, errorJson("the file is not a PDF"), 400);

        string text, error;
        if (!pdfToText(req.body, text, error)) {
            int status = error.find("not found") != string::npos ? 503 : 422;   // missing tool vs bad file
            return sendJson(res, errorJson(error), status);
        }

        AuditData audit = parseAuditText(text);
        if (!isUsableAudit(audit)) {
            json body = errorJson("this PDF does not look like a UMass Boston degree audit");
            body["warnings"] = audit.warnings;
            return sendJson(res, body, 422);
        }
        if (!store.set(audit, error)) return sendJson(res, errorJson(error), 500);

        // Planned courses this audit shows as completed or in progress leave the plan.
        json body = meJson(audit);
        vector<PlanEntry> dropped;
        if (!plan.dropTaken(audit, dropped, error))
            body["warnings"].push_back("could not update your plan: " + error);
        for (const PlanEntry& e : dropped)
            body["warnings"].push_back(e.courseCode + " was removed from your plan: the audit shows it as taken");
        sendJson(res, body);
    });

    server.Get("/api/me", [&store](const httplib::Request&, httplib::Response& res) {
        optional<AuditData> audit = store.get();
        if (!audit) return sendJson(res, errorJson("no degree audit uploaded yet"), 404);
        sendJson(res, meJson(*audit));
    });

    server.Get("/api/me/dashboard", [&app, &store, &plan](const httplib::Request&, httplib::Response& res) {
        optional<AuditData> audit = store.get();
        if (!audit) return sendJson(res, errorJson("no degree audit uploaded yet"), 404);
        sendJson(res, dashboardJson(app, *audit, currentTerm(), plan.entries()));
    });

    // The plan belongs to the student: removing the audit removes it too.
    server.Delete("/api/me/audit", [&store, &plan](const httplib::Request&, httplib::Response& res) {
        string error;
        if (!store.clear(error)) return sendJson(res, errorJson(error), 500);
        if (!plan.clear(error)) return sendJson(res, errorJson(error), 500);
        res.status = 204;
    });

    // ---- plan entries (doc/data-contract.md). The check and the save are two steps: two requests
    //      at the very same moment could both pass the check. Fine for one local user. ----

    // { "courseCode": "CS436", "termId": "2027FA" } -> 201 PlanEntry
    server.Post("/api/plan/entries", [&app, &store, &plan](const httplib::Request& req, httplib::Response& res) {
        optional<AuditData> audit = store.get();
        if (!audit) return sendJson(res, errorJson("no degree audit uploaded yet"), 404);
        string code, term, error;
        if (!stringField(req.body, "courseCode", code) || !stringField(req.body, "termId", term))
            return sendJson(res, errorJson("the body must be JSON with courseCode and termId"), 400);

        Placement p = checkPlacement(app.catalog, *audit, plan.entries(), code, term, currentTerm());
        if (!p.ok()) return sendRefusal(res, p);
        PlanEntry added;
        if (!plan.add(code, term, added, error)) return sendJson(res, errorJson(error), 500);
        sendJson(res, planEntryJson(app, *audit, plan.entries(), added), 201);
    });

    // { "termId": "2028SP" } -> 200 PlanEntry
    server.Patch(R"(/api/plan/entries/([^/]+))", [&app, &store, &plan](const httplib::Request& req,
                                                                         httplib::Response& res) {
        optional<AuditData> audit = store.get();
        if (!audit) return sendJson(res, errorJson("no degree audit uploaded yet"), 404);
        const string id = req.matches[1];
        if (isAuditEntryId(id))
            return sendJson(res, errorJson("only planned courses can be moved"), 409);
        optional<PlanEntry> entry = plan.find(id);
        if (!entry) return sendJson(res, errorJson("unknown plan entry " + id), 404);
        string term, error;
        if (!stringField(req.body, "termId", term))
            return sendJson(res, errorJson("the body must be JSON with termId"), 400);

        Placement p = checkPlacement(app.catalog, *audit, plan.entries(), entry->courseCode, term,
                                     currentTerm(), id);
        if (!p.ok()) return sendRefusal(res, p);
        PlanEntry moved;
        if (!plan.setTerm(id, term, moved, error)) return sendJson(res, errorJson(error), 500);
        sendJson(res, planEntryJson(app, *audit, plan.entries(), moved));
    });

    // -> 204. Allowed even when a later planned course needs this one: the dashboard then lists
    //    the missing course in that course's unmetPrereqs, and the page warns.
    server.Delete(R"(/api/plan/entries/([^/]+))", [&store, &plan](const httplib::Request& req,
                                                                    httplib::Response& res) {
        if (!store.get()) return sendJson(res, errorJson("no degree audit uploaded yet"), 404);
        const string id = req.matches[1];
        if (isAuditEntryId(id))
            return sendJson(res, errorJson("only planned courses can be removed"), 409);
        if (!plan.find(id)) return sendJson(res, errorJson("unknown plan entry " + id), 404);
        string error;
        if (!plan.remove(id, error)) return sendJson(res, errorJson(error), 500);
        res.status = 204;
    });
}
