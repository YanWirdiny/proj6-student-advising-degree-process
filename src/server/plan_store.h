#pragma once
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "audit_parser.h"
#include "courses.h"
using namespace std;
using json = nlohmann::json;

// The student's planned courses (doc/data-contract.md, data/plan.json). Only planned courses are
// stored here; completed and in-progress courses come from the degree audit (StudentStore).

// One planned course. `id` is "e" + a number, stable for the life of the entry (PATCH and DELETE
// use it).
struct PlanEntry {
    string id;
    string courseCode;      // canonical, e.g. "CS436"
    string termId;          // "2027FA"
    bool   isPlaceholder = false;   // slots such as "CS4XX"; not accepted yet, kept for the file format
};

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

// ---- storage ----

// Kept in memory and in a JSON file (default data/plan.json, git-ignored) so a restart keeps it.
// Thread-safe. The store does not check placements: callers run checkPlacement first.
class PlanStore {
public:
    explicit PlanStore(const string& path) : path_(path) {}

    // Reads the file if it exists. A missing file is an empty plan, not an error.
    bool load(vector<string>& errors);

    vector<PlanEntry>   entries() const;
    optional<PlanEntry> find(const string& id) const;

    // Each change is saved before it returns. On a write error nothing changes in memory.
    bool add(const string& courseCode, const string& termId, PlanEntry& added, string& error);
    bool setTerm(const string& id, const string& termId, PlanEntry& moved, string& error);   // false + error for an unknown id
    bool remove(const string& id, string& error);                                         // false + error for an unknown id
    bool clear(string& error);                                                            // forget everything + delete the file

    // After a new audit upload: removes planned courses the audit shows as completed (passing
    // grade) or in progress, and lists them in `dropped`. A failed attempt stays planned.
    bool dropTaken(const AuditData& audit, vector<PlanEntry>& dropped, string& error);

private:
    bool save(int nextId, const vector<PlanEntry>& entries, string& error);   // caller holds mutex_

    string            path_;
    mutable mutex     mutex_;
    int               nextId_ = 1;
    vector<PlanEntry> entries_;
};

// The file's shape: { "nextId": 3, "entries": [ PlanEntry, ... ] }. Throws json::exception on
// malformed input.
json              planToJson(int nextId, const vector<PlanEntry>& entries);
vector<PlanEntry> planEntriesFromJson(const json& j, int& nextId);
