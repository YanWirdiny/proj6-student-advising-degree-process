#include "plan_rules.h"
#include <algorithm>
#include "student.h"
#include "terms.h"

using namespace std;

// ---- the audit as the planner sees it ----

AuditData auditThrough(const AuditData& audit, const string& currentTerm) {
    AuditData out = audit;
    int now = termOrder(currentTerm);
    out.records.clear();
    for (const CourseRecord& r : audit.records)
        if (!(r.status == CourseStatus::IN_PROGRESS && termOrder(r.term) > now)) out.records.push_back(r);
    return out;
}

const CourseRecord* takenRecord(const string& code, const AuditData& audit) {
    for (const CourseRecord& r : audit.records)
        if (r.code == code && (r.status == CourseStatus::IN_PROGRESS || earnsCredit(r.grade))) return &r;
    return nullptr;
}

// ---- prerequisites in time ----

// Is `code` taken before the term numbered `limit` (or by it, when `sameTermOk`)? Counts passed
// and in-progress audit records and plan entries other than `ignoreId`.
static bool scheduledBy(const string& code, int limit, bool sameTermOk, const AuditData& audit,
                        const vector<PlanEntry>& plan, const string& ignoreId) {
    auto inTime = [&](const string& term) {
        int order = termOrder(term);
        return sameTermOk ? order <= limit : order < limit;
    };
    for (const CourseRecord& r : audit.records)
        if (r.code == code && (r.status == CourseStatus::IN_PROGRESS || earnsCredit(r.grade)) && inTime(r.term))
            return true;
    for (const PlanEntry& e : plan)
        if (e.id != ignoreId && e.courseCode == code && inTime(e.termId)) return true;
    return false;
}

// Prerequisites of `course` not taken before the term numbered `order`, then co-requisites not
// taken by it. Shared by checkPlacement (before saving) and unmetPrereqs (after the plan changed).
static vector<string> missingFor(const Course& course, int order, const AuditData& audit,
                                 const vector<PlanEntry>& plan, const string& ignoreId) {
    vector<string> missing;
    for (const string& p : course.prereqs)
        if (!scheduledBy(p, order, false, audit, plan, ignoreId)) missing.push_back(p);
    for (const string& c : course.coreqs)
        if (!scheduledBy(c, order, true, audit, plan, ignoreId)) missing.push_back(c);
    return missing;
}

vector<string> unmetPrereqs(const Courses& catalog, const AuditData& audit, const vector<PlanEntry>& plan,
                            const PlanEntry& entry) {
    const Course* course = catalog.find(entry.courseCode);
    if (!course) return {};
    return missingFor(*course, termOrder(entry.termId), audit, plan, entry.id);
}

// ---- placement ----

static Placement fail(PlacementProblem problem, const string& message, const vector<string>& courses = {}) {
    return { problem, message, courses };
}

Placement checkPlacement(const Courses& catalog, const AuditData& audit, const vector<PlanEntry>& plan,
                         const string& courseCode, const string& termId, const string& currentTerm,
                         const string& movingId) {
    using P = PlacementProblem;
    if (!isValidTerm(termId)) return fail(P::INVALID_TERM, "invalid term \"" + termId + "\"");

    const Course* course = catalog.find(courseCode);
    if (!course) return fail(P::UNKNOWN_COURSE, "unknown course " + courseCode);
    const string& code = course->code;   // canonical form

    int order = termOrder(termId);
    if (order <= termOrder(currentTerm))
        return fail(P::PAST_TERM, "only terms after " + termLabel(currentTerm) + " can be planned");

    if (const CourseRecord* r = takenRecord(code, audit))
        return fail(P::ALREADY_TAKEN, code + (r->status == CourseStatus::IN_PROGRESS ? " is in progress in "
                                                                                     : " was completed in ")
                                          + termLabel(r->term));
    for (const PlanEntry& e : plan)
        if (e.id != movingId && e.courseCode == code)
            return fail(P::ALREADY_PLANNED, code + " is already planned in " + termLabel(e.termId));

    // Prerequisites in an earlier term; co-requisites in the same term or earlier.
    vector<string> unmet = missingFor(*course, order, audit, plan, movingId);
    if (!unmet.empty()) return fail(P::UNMET_PREREQS, "unmet prerequisites", unmet);

    // Moving: no other planned course may lose this one as its prerequisite or co-requisite.
    if (!movingId.empty()) {
        vector<string> broken;
        for (const PlanEntry& e : plan) {
            if (e.id == movingId) continue;
            const Course* later = catalog.find(e.courseCode);
            if (!later) continue;
            int laterOrder = termOrder(e.termId);
            bool needsEarlier = find(later->prereqs.begin(), later->prereqs.end(), code) != later->prereqs.end()
                                && laterOrder <= order;
            bool needsSameOrEarlier = find(later->coreqs.begin(), later->coreqs.end(), code) != later->coreqs.end()
                                      && laterOrder < order;
            if (needsEarlier || needsSameOrEarlier) broken.push_back(e.courseCode);
        }
        if (!broken.empty())
            return fail(P::BREAKS_LATER, "planned courses need " + code + " earlier", broken);
    }
    return {};
}
