#include "plan_store.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "course_code.h"
#include "student.h"
#include "terms.h"

using namespace std;

//  placement rules 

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

// The audit record that makes `code` taken: in progress, or completed with a passing grade.
// nullptr when the course was never taken or only failed / withdrawn.
static const CourseRecord* takenRecord(const string& code, const AuditData& audit) {
    for (const CourseRecord& r : audit.records)
        if (r.code == code && (r.status == CourseStatus::IN_PROGRESS || earnsCredit(r.grade))) return &r;
    return nullptr;
}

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

// file format 

json planToJson(int nextId, const vector<PlanEntry>& entries) {
    json list = json::array();
    for (const PlanEntry& e : entries)
        list.push_back({ { "id", e.id }, { "courseCode", e.courseCode }, { "termId", e.termId },
                         { "isPlaceholder", e.isPlaceholder } });
    return { { "nextId", nextId }, { "entries", list } };
}

vector<PlanEntry> planEntriesFromJson(const json& j, int& nextId) {
    nextId = j.at("nextId");
    vector<PlanEntry> entries;
    for (const json& e : j.at("entries"))
        entries.push_back({ e.at("id"), e.at("courseCode"), e.at("termId"), e.at("isPlaceholder") });
    return entries;
}

//  storage 

bool PlanStore::load(vector<string>& errors) {
    lock_guard<mutex> lock(mutex_);
    ifstream in(path_);
    if (!in) return true;   // nothing planned yet
    try {
        json j;
        in >> j;
        int nextId = 1;
        entries_ = planEntriesFromJson(j, nextId);
        nextId_  = nextId;
        return true;
    } catch (const json::exception& e) {
        errors.push_back("cannot read " + path_ + ": " + e.what());
        return false;
    }
}

vector<PlanEntry> PlanStore::entries() const {
    lock_guard<mutex> lock(mutex_);
    return entries_;
}

optional<PlanEntry> PlanStore::find(const string& id) const {
    lock_guard<mutex> lock(mutex_);
    for (const PlanEntry& e : entries_)
        if (e.id == id) return e;
    return nullopt;
}

// Write a temporary file, then rename: a crash never leaves a half-written plan file.
bool PlanStore::save(int nextId, const vector<PlanEntry>& entries, string& error) {
    error_code ec;
    filesystem::path target(path_);
    if (target.has_parent_path()) filesystem::create_directories(target.parent_path(), ec);
    string tmp = path_ + ".tmp";
    {
        ofstream out(tmp);
        if (!out) { error = "cannot write " + tmp; return false; }
        out << planToJson(nextId, entries).dump(2) << "\n";
        if (!out) { error = "cannot write " + tmp; return false; }
    }
    if (rename(tmp.c_str(), path_.c_str()) != 0) { error = "cannot save " + path_; return false; }
    return true;
}

bool PlanStore::add(const string& courseCode, const string& termId, PlanEntry& added, string& error) {
    lock_guard<mutex> lock(mutex_);
    PlanEntry entry{ "e" + to_string(nextId_), normalizeCode(courseCode), termId, false };
    vector<PlanEntry> next = entries_;
    next.push_back(entry);
    if (!save(nextId_ + 1, next, error)) return false;
    entries_ = next;
    ++nextId_;
    added = entry;
    return true;
}

bool PlanStore::setTerm(const string& id, const string& termId, PlanEntry& moved, string& error) {
    lock_guard<mutex> lock(mutex_);
    vector<PlanEntry> next = entries_;
    auto it = find_if(next.begin(), next.end(), [&](const PlanEntry& e) { return e.id == id; });
    if (it == next.end()) { error = "unknown plan entry " + id; return false; }
    it->termId = termId;
    if (!save(nextId_, next, error)) return false;
    moved = *it;
    entries_ = next;
    return true;
}

bool PlanStore::remove(const string& id, string& error) {
    lock_guard<mutex> lock(mutex_);
    vector<PlanEntry> next = entries_;
    auto it = find_if(next.begin(), next.end(), [&](const PlanEntry& e) { return e.id == id; });
    if (it == next.end()) { error = "unknown plan entry " + id; return false; }
    next.erase(it);
    if (!save(nextId_, next, error)) return false;
    entries_ = next;
    return true;
}

bool PlanStore::dropTaken(const AuditData& audit, vector<PlanEntry>& dropped, string& error) {
    lock_guard<mutex> lock(mutex_);
    vector<PlanEntry> keep;
    for (const PlanEntry& e : entries_)
        (takenRecord(e.courseCode, audit) ? dropped : keep).push_back(e);
    if (dropped.empty()) return true;   // nothing to save
    if (!save(nextId_, keep, error)) { dropped.clear(); return false; }
    entries_ = keep;
    return true;
}

bool PlanStore::clear(string& error) {
    lock_guard<mutex> lock(mutex_);
    error_code ec;
    filesystem::remove(path_, ec);
    if (ec) { error = "cannot delete " + path_; return false; }
    entries_.clear();
    nextId_ = 1;
    return true;
}
