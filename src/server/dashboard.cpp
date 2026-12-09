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

// The audit record of `code`, for describing a planned course outside the catalog (a registration
// copied from the audit, e.g. ART104L). nullptr when the audit does not have it.
static const CourseRecord* recordOf(const AuditData& audit, const string& code) {
    for (const CourseRecord& r : audit.records)
        if (r.code == code) return &r;
    return nullptr;
}

static bool byTermThenCode(const string& termA, const string& codeA, const string& termB, const string& codeB) {
    return termOrder(termA) != termOrder(termB) ? termOrder(termA) < termOrder(termB) : codeA < codeB;
}

// ---- the plan and the Advisor ----

// A planned course the audit now shows as taken (its term became the current one, or a new audit
// has it) is shown from the audit only.
static vector<PlanEntry> plannedNotTaken(const vector<PlanEntry>& planEntries, const AuditData& audit) {
    vector<PlanEntry> planned;
    for (const PlanEntry& e : planEntries)
        if (!takenRecord(e.courseCode, audit)) planned.push_back(e);
    return planned;
}

// The plan as the Advisor counts it. A course outside the catalog takes its credits from the audit.
static vector<PlannedCourse> plannedForAdvisor(const AppData& app, const AuditData& fullAudit,
                                               const vector<PlanEntry>& planned) {
    vector<PlannedCourse> out;
    for (const PlanEntry& e : planned) {
        const CourseRecord* r = app.catalog.find(e.courseCode) ? nullptr : recordOf(fullAudit, e.courseCode);
        out.push_back({ e.courseCode, e.termId, r ? r->credits : 0 });
    }
    return out;
}

// ---- requirements ----

// The four requirement groups with each item's status. Fills `groupOf`: the group each real
// course counted in, which decides its band in the plan tree.
static json requirementsJson(const AuditReport& report, const AuditData& audit, map<string, string>& groupOf) {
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
    return requirements;
}

// ---- the plan tree: entries, the courses they reference, the terms that hold one ----

struct TreeParts {
    json        plan    = json::array();
    json        courses = json::object();
    set<string> usedTerms;     // terms holding a course (summer and winter get a column only then)
    string      firstTerm;     // earliest audit course, "" without one
    string      lastTerm;      // latest audit course
    string      lastPlanned;   // latest planned term, "" when nothing is planned
};

// The group a course shows in: where the Advisor counted it, else from the course alone.
static string groupFor(const map<string, string>& groupOf, const Course* course, const string& code) {
    auto g = groupOf.find(code);
    return g != groupOf.end() ? g->second : course ? catalogGroup(*course) : "elective";
}

// Courses from the audit (the planner view) in term order. Failed and withdrawn ones are not on the
// tree, but their terms still count for the first and last term.
static void addAuditCourses(const AppData& app, const AuditData& audit, const map<string, string>& groupOf,
                            TreeParts& tree) {
    vector<CourseRecord> records = audit.records;
    sort(records.begin(), records.end(), [](const CourseRecord& a, const CourseRecord& b) {
        return byTermThenCode(a.term, a.code, b.term, b.code);
    });
    if (!records.empty()) {
        tree.firstTerm = records.front().term;
        tree.lastTerm  = records.back().term;
    }
    for (const CourseRecord& r : records) {
        if (r.status == CourseStatus::COMPLETED && !earnsCredit(r.grade)) continue;   // F, W
        const Course* course = app.catalog.find(r.code);
        tree.plan.push_back({
            { "id", "r:" + r.code + ":" + r.term }, { "courseCode", r.code }, { "termId", r.term },
            { "status", r.status == CourseStatus::COMPLETED ? "done" : "in_progress" },
            { "isPlaceholder", false },
            { "group", groupFor(groupOf, course, r.code) },
            { "unmetPrereqs", json::array() },
        });
        tree.courses[r.code] = course ? courseJson(*course) : courseFromAudit(audit, r);
        tree.usedTerms.insert(r.term);
    }
}

// Planned courses after the audit's, by term then code, each with what it now misses.
static void addPlannedCourses(const AppData& app, const AuditData& audit, const AuditData& fullAudit,
                              const vector<PlanEntry>& planned, const map<string, string>& groupOf,
                              TreeParts& tree) {
    vector<PlanEntry> sorted = planned;
    sort(sorted.begin(), sorted.end(), [](const PlanEntry& a, const PlanEntry& b) {
        return byTermThenCode(a.termId, a.courseCode, b.termId, b.courseCode);
    });
    for (const PlanEntry& e : sorted) {
        const Course* course = app.catalog.find(e.courseCode);
        tree.plan.push_back({
            { "id", e.id }, { "courseCode", e.courseCode }, { "termId", e.termId },
            { "status", "planned" }, { "isPlaceholder", e.isPlaceholder },
            { "group", groupFor(groupOf, course, e.courseCode) },
            { "unmetPrereqs", unmetPrereqs(app.catalog, audit, planned, e) },
        });
        if (course) tree.courses[e.courseCode] = courseJson(*course);
        else if (const CourseRecord* r = recordOf(fullAudit, e.courseCode))
            tree.courses[e.courseCode] = courseFromAudit(fullAudit, *r);
        tree.usedTerms.insert(e.termId);
        tree.lastPlanned = e.termId;
    }
}

// Remaining requirement courses too, so the page can describe them.
static void addRequirementCourses(const AppData& app, const AuditReport& report, json& courses) {
    for (const RequirementGroupStatus& g : report.groups)
        for (const RequirementItemStatus& i : g.items)
            if (!i.isPlaceholder && !courses.contains(i.code))
                if (const Course* c = app.catalog.find(i.code)) courses[i.code] = courseJson(*c);
}

// ---- summary and terms ----

// The estimate from the remaining credits, but never before the last planned term.
static string graduationTerm(const AuditData& audit, const AuditSummary& sum, const string& lastPlanned) {
    double stillNeeded = sum.creditsRequired - sum.creditsEarned - sum.creditsInProgress - sum.creditsPlanned;
    string graduation = expectedGraduation(audit, stillNeeded);
    return termOrder(lastPlanned) > termOrder(graduation) ? lastPlanned : graduation;
}

static json summaryJson(const AppData& app, const AuditData& audit, const Student& student,
                        const AuditSummary& sum, const string& graduation) {
    DisplayName name = displayName(audit.info.name);
    static const char* kStanding[] = { "Freshman", "Sophomore", "Junior", "Senior" };
    return {
        { "student", {
            { "name", name.full },
            { "firstName", name.first },
            { "initials", name.initials },
            { "program", app.majorRules.program.empty() ? audit.info.major : app.majorRules.program },
            { "standing", kStanding[static_cast<int>(student.standing())] },
            { "expectedGrad", termLabel(graduation) },
        } },
        { "creditsEarned", sum.creditsEarned },
        { "creditsInProgress", sum.creditsInProgress },
        { "creditsRequired", sum.creditsRequired },
        { "gpa", sum.gpa < 0 ? json(nullptr) : json(sum.gpa) },
        { "requirementsLeft", sum.requirementsLeft },
        { "inProgressCount", sum.inProgressCount },
        { "needsReviewCount", sum.needsReviewCount },
    };
}

// Every fall and spring from the first course to the latest of (last course, graduation, now, last
// planned term), then one spare term to move courses into; plus any summer or winter term that
// holds a course. Empty without audit courses.
static json termsJson(const TreeParts& tree, const string& graduation, const string& currentTerm) {
    json terms = json::array();
    if (tree.firstTerm.empty()) return terms;
    string last = tree.lastTerm;
    for (const string& t : { graduation, currentTerm, tree.lastPlanned })
        if (termOrder(t) > termOrder(last)) last = t;
    last = nextRegularTerm(last);
    static const char* kSeasons[] = { "WI", "SP", "SU", "FA" };   // termOrder = year * 4 + season
    int firstYear = academicYearOf(tree.firstTerm);
    for (int order = termOrder(tree.firstTerm); order <= termOrder(last); ++order) {
        string id = to_string(order / 4) + kSeasons[order % 4];
        bool regular = id.substr(4) == "FA" || id.substr(4) == "SP";
        if (!regular && !tree.usedTerms.count(id)) continue;
        int ay = academicYearOf(id);
        terms.push_back({
            { "id", id }, { "label", termLabel(id) }, { "year", ay - firstYear + 1 },
            { "academicYear", to_string(ay) + "–" + to_string(ay + 1).substr(2) },   // "2026–27"
            { "isCurrent", id == currentTerm },
        });
    }
    return terms;
}

// ---- the dashboard ----

json dashboardJson(const AppData& app, const AuditData& fullAudit, const string& currentTerm,
                   const vector<PlanEntry>& planEntries) {
    // Future registrations live in the plan (copied there on upload), not in the audit view.
    const AuditData audit = auditThrough(fullAudit, currentTerm);
    const vector<PlanEntry> planned = plannedNotTaken(planEntries, audit);

    vector<string> warnings;
    Student student = buildStudent(audit, warnings);
    AuditReport report = auditStudent(student, app.catalog, app.majorRules, app.distributionRules,
                                      plannedForAdvisor(app, fullAudit, planned), audit.slotStatus);
    for (const string& w : report.warnings) warnings.push_back(w);

    map<string, string> groupOf;
    json requirements = requirementsJson(report, audit, groupOf);
    TreeParts tree;
    addAuditCourses(app, audit, groupOf, tree);
    addPlannedCourses(app, audit, fullAudit, planned, groupOf, tree);
    addRequirementCourses(app, report, tree.courses);
    string graduation = graduationTerm(audit, report.summary, tree.lastPlanned);

    return {
        { "summary", summaryJson(app, audit, student, report.summary, graduation) },
        { "terms", termsJson(tree, graduation, currentTerm) },
        { "plan", tree.plan },
        { "courses", tree.courses },
        { "requirements", requirements },
        { "version", { { "id", report.versionId }, { "label", report.versionLabel } } },
        { "warnings", warnings },
    };
}
