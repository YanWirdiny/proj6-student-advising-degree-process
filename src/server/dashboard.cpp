#include "dashboard.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include "course_code.h"
#include "terms.h"

using namespace std;

DisplayName displayName(const string& auditName) {
    auto trim = [](const string& s) {
        size_t b = s.find_first_not_of(' '), e = s.find_last_not_of(' ');
        return b == string::npos ? string() : s.substr(b, e - b + 1);
    };
    DisplayName out;
    size_t comma = auditName.find(',');
    string last = trim(comma == string::npos ? auditName : auditName.substr(0, comma));
    string rest = comma == string::npos ? "" : trim(auditName.substr(comma + 1));
    out.first    = rest.substr(0, rest.find(' '));
    out.full     = rest.empty() ? last : rest + " " + last;
    if (!out.first.empty()) out.initials += static_cast<char>(toupper(static_cast<unsigned char>(out.first[0])));
    if (!last.empty())      out.initials += static_cast<char>(toupper(static_cast<unsigned char>(last[0])));
    if (out.first.empty())  out.first = last;
    return out;
}

static string latestTerm(const AuditData& audit) {
    string latest;
    for (const CourseRecord& r : audit.records)
        if (latest.empty() || termOrder(r.term) > termOrder(latest)) latest = r.term;
    return latest;
}

string expectedGraduation(const AuditData& audit, double creditsStillNeeded) {
    string term = latestTerm(audit);
    if (term.empty()) return "";
    for (int n = static_cast<int>(ceil(max(0.0, creditsStillNeeded) / kCreditsPerTerm)); n > 0; --n)
        term = nextRegularTerm(term);
    return term;
}

// A course the page references that the catalog doesn't know (transfer equivalents like
// CS8101): described from the audit instead.
static json courseFromAudit(const AuditData& audit, const CourseRecord& r) {
    auto title = audit.titles.find(r.code);
    Course c;
    c.code     = r.code;
    c.name     = title == audit.titles.end() ? "" : title->second;
    c.credits  = r.credits;
    c.category = subjectOf(r.code) == "CS" ? CourseCategory::CS : CourseCategory::GEN_ED;
    return courseJson(c);
}

json dashboardJson(const AppData& app, const AuditData& audit, const string& currentTerm,
                   const vector<PlanEntry>& planned) {
    vector<string> warnings;
    Student student = buildStudent(audit, warnings);
    vector<PlannedCourse> plannedCourses;
    for (const PlanEntry& e : planned) plannedCourses.push_back({ e.courseCode, e.termId });
    AuditReport report = auditStudent(student, app.catalog, app.majorRules, app.distributionRules,
                                      plannedCourses, audit.slotStatus);
    for (const string& w : report.warnings) warnings.push_back(w);

    // ---- requirements, and which group each real course counted in ----
    map<string, string> groupOf;
    json requirements = json::array();
    for (const RequirementGroupStatus& g : report.groups) {
        json items = json::array();
        for (const RequirementItemStatus& i : g.items) {
            if (!i.isPlaceholder) groupOf.emplace(i.code, g.id);
            string title = i.title;
            if (title.empty() && audit.titles.count(i.code)) title = audit.titles.at(i.code);
            items.push_back({
                { "code", i.code }, { "title", title },
                { "credits", i.credits > 0 ? json(i.credits) : json(nullptr) },
                { "status", statusName(i.status) }, { "isPlaceholder", i.isPlaceholder },
                { "auditOnly", i.auditOnly }, { "note", i.note },
                { "explanation", i.explanation },
                { "evidenceCourseCodes", i.evidenceCourseCodes },
                { "reviewReasons", i.reviewReasons },
            });
        }
        requirements.push_back({ { "id", g.id }, { "name", g.name }, { "done", g.done() },
                                 { "total", g.total() }, { "items", items } });
    }

    // ---- the student's courses, placed in their terms ----
    vector<CourseRecord> records = audit.records;
    sort(records.begin(), records.end(), [](const CourseRecord& a, const CourseRecord& b) {
        return termOrder(a.term) != termOrder(b.term) ? termOrder(a.term) < termOrder(b.term) : a.code < b.code;
    });
    json plan = json::array();
    json courses = json::object();
    set<string> usedTerms;
    for (const CourseRecord& r : records) {
        if (r.status == CourseStatus::COMPLETED && !earnsCredit(r.grade)) continue;   // F, W: not on the tree
        const Course* course = app.catalog.find(r.code);
        auto g = groupOf.find(r.code);
        plan.push_back({
            { "id", "r:" + r.code + ":" + r.term }, { "courseCode", r.code }, { "termId", r.term },
            { "status", r.status == CourseStatus::COMPLETED ? "done" : "in_progress" },
            { "isPlaceholder", false },
            { "group", g != groupOf.end() ? g->second : course ? catalogGroup(*course) : "elective" },
            { "unmetPrereqs", json::array() },
        });
        courses[r.code] = course ? courseJson(*course) : courseFromAudit(audit, r);
        usedTerms.insert(r.term);
    }
    // Planned courses after the audit's, by term then code.
    vector<PlanEntry> plannedSorted = planned;
    sort(plannedSorted.begin(), plannedSorted.end(), [](const PlanEntry& a, const PlanEntry& b) {
        return termOrder(a.termId) != termOrder(b.termId) ? termOrder(a.termId) < termOrder(b.termId)
                                                          : a.courseCode < b.courseCode;
    });
    string lastPlanned;
    for (const PlanEntry& e : plannedSorted) {
        const Course* course = app.catalog.find(e.courseCode);
        auto g = groupOf.find(e.courseCode);
        plan.push_back({
            { "id", e.id }, { "courseCode", e.courseCode }, { "termId", e.termId },
            { "status", "planned" }, { "isPlaceholder", e.isPlaceholder },
            { "group", g != groupOf.end() ? g->second : course ? catalogGroup(*course) : "elective" },
            { "unmetPrereqs", unmetPrereqs(app.catalog, audit, planned, e) },
        });
        if (course) courses[e.courseCode] = courseJson(*course);
        usedTerms.insert(e.termId);
        lastPlanned = e.termId;
    }
    for (const RequirementGroupStatus& g : report.groups)          // remaining requirement courses too
        for (const RequirementItemStatus& i : g.items)
            if (!i.isPlaceholder && !courses.contains(i.code))
                if (const Course* c = app.catalog.find(i.code)) courses[i.code] = courseJson(*c);

    // ---- summary ----
    const AuditSummary& sum = report.summary;
    double stillNeeded = sum.creditsRequired - sum.creditsEarned - sum.creditsInProgress - sum.creditsPlanned;
    string graduation = expectedGraduation(audit, stillNeeded);
    if (termOrder(lastPlanned) > termOrder(graduation)) graduation = lastPlanned;   // the plan runs later
    DisplayName name = displayName(audit.info.name);
    static const char* kStanding[] = { "Freshman", "Sophomore", "Junior", "Senior" };
    json summary = {
    { "student", {
        { "name", name.full },
        { "firstName", name.first },
        { "initials", name.initials },
        { "program", app.majorRules.program.empty() ? audit.info.major : app.majorRules.program },
        { "standing", kStanding[static_cast<int>(student.standing())] },
        { "expectedGrad", termLabel(graduation) }
    } },
    { "creditsEarned", sum.creditsEarned },
    { "creditsInProgress", sum.creditsInProgress },
    { "creditsRequired", sum.creditsRequired },
    { "gpa", sum.gpa < 0 ? json(nullptr) : json(sum.gpa) },
    { "requirementsLeft", sum.requirementsLeft },
    { "inProgressCount", sum.inProgressCount },
    { "needsReviewCount", sum.needsReviewCount },
};

    // ---- terms: every fall and spring from the first course to graduation (and now, and the last
    //      planned term), then one spare term to move courses into; plus any summer or winter
    //      term that holds a course ----
    json terms = json::array();
    if (!records.empty()) {
        string first = records.front().term;
        string last = records.back().term;
        for (const string& t : { graduation, currentTerm, lastPlanned })
            if (termOrder(t) > termOrder(last)) last = t;
        last = nextRegularTerm(last);
        static const char* kSeasons[] = { "WI", "SP", "SU", "FA" };   // termOrder = year * 4 + season
        int firstYear = academicYearOf(first);
        for (int order = termOrder(first); order <= termOrder(last); ++order) {
            string id = to_string(order / 4) + kSeasons[order % 4];
            bool regular = id.substr(4) == "FA" || id.substr(4) == "SP";
            if (!regular && !usedTerms.count(id)) continue;
            int ay = academicYearOf(id);
            terms.push_back({
                { "id", id }, { "label", termLabel(id) }, { "year", ay - firstYear + 1 },
                { "academicYear", to_string(ay) + "–" + to_string(ay + 1).substr(2) },   // "2026–27"
                { "isCurrent", id == currentTerm },
            });
        }
    }

    return {
        { "summary", summary },
        { "terms", terms },
        { "plan", plan },
        { "courses", courses },
        { "requirements", requirements },
        { "version", { { "id", report.versionId }, { "label", report.versionLabel } } },
        { "warnings", warnings },
    };
}
