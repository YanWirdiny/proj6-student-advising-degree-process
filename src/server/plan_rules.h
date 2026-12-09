#pragma once
#include <string>
#include <vector>
#include "audit_parser.h"
#include "courses.h"
using namespace std;

// The rules of the student's plan (doc/data-contract.md, plan endpoints): what a planned course
// is, how the planner reads the audit, and whether a course can go in a term. Plain functions, no
// storage and no HTTP, so tests call them directly. Storage is in plan_store.h.

// One planned course. `id` is "e" + a number, stable for the life of the entry (PATCH and DELETE
// use it).
struct PlanEntry {
    string id;
    string courseCode;      // canonical, e.g. "CS436"
    string termId;          // "2027FA"
    bool   isPlaceholder = false;   // slots such as "CS4XX"; not accepted yet, kept for the file format
};

// ---- the audit as the planner sees it ----

// The plan owns every term after the current one. Courses the audit shows registered (in progress)
// for a later term are copied into the plan on upload (PlanStore::importRegistered); this returns
// the audit without them, so they are not counted twice and a removed one stays removed.
// Completed records and the current term's are kept.
AuditData auditThrough(const AuditData& audit, const string& currentTerm);

// The record that makes `code` taken: in progress, or completed with a passing grade. nullptr when
// never taken or only failed / withdrawn. Pass auditThrough(...) to ignore future registrations.
const CourseRecord* takenRecord(const string& code, const AuditData& audit);

// ---- placement rules ----

// Why a course cannot go in a term. NONE means it can.
enum class PlacementProblem {
    NONE,
    INVALID_TERM,      // the term id is malformed                                   -> 400
    UNKNOWN_COURSE,    // not in the catalog                                         -> 404
    PAST_TERM,         // the current term or earlier                                -> 409
    ALREADY_TAKEN,     // completed with a passing grade, or in progress             -> 409
    ALREADY_PLANNED,   // another plan entry has the same course                     -> 409
    UNMET_PREREQS,     // a prerequisite is not in an earlier term (or a co-requisite
                       // not in the same term or earlier)                           -> 409
    BREAKS_LATER,      // moving it would put it after a planned course that needs it -> 409
};

struct Placement {
    PlacementProblem problem = PlacementProblem::NONE;
    string           message;   // for the API's "error" field; "" when NONE
    vector<string>   courses;   // UNMET_PREREQS: the missing courses; BREAKS_LATER: the courses that need it

    bool ok() const { return problem == PlacementProblem::NONE; }
};

// Can `courseCode` be planned in `termId`? Checks, in this order: term id, catalog, past term,
// already taken, already planned, prerequisites and co-requisites, and (when moving) planned
// courses that depend on it.
//   audit        the student's completed and in-progress courses. A failed or withdrawn attempt
//                (F, W, ...) neither blocks planning the course again nor satisfies a prerequisite.
//   plan         the current plan entries
//   currentTerm  "2026FA"; only later terms can be planned
//   movingId     the entry being moved (PATCH), or "" when adding. That entry is ignored as a
//                duplicate and as a prerequisite source.
Placement checkPlacement(const Courses& catalog, const AuditData& audit, const vector<PlanEntry>& plan,
                         const string& courseCode, const string& termId, const string& currentTerm,
                         const string& movingId = "");

// Prerequisites and co-requisites of a saved plan entry that are no longer scheduled in time,
// e.g. after the student removed a prerequisite or a new audit shows it failed. Empty when all
// are met, or when the course is unknown. Removing a course is allowed even when a later course
// needs it; the dashboard reports this list on each planned course so the page can warn.
vector<string> unmetPrereqs(const Courses& catalog, const AuditData& audit, const vector<PlanEntry>& plan,
                            const PlanEntry& entry);
