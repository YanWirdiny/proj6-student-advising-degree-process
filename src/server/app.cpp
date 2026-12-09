// The server's data and the API's JSON shapes (doc/data-contract.md). No routes here: they are in
// routes_catalog.cpp, routes_student.cpp and routes_plan.cpp.

#include "app.h"
#include <algorithm>
#include <cctype>
#include <ctime>
#include <set>
#include "catalog_loader.h"
#include "course_code.h"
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

string currentTerm() {
    time_t now = time(nullptr);
    tm local{};
    localtime_r(&now, &local);
    return termForDate(local.tm_year + 1900, local.tm_mon + 1);
}

// ---- catalog ----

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

// ---- the current student ----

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
