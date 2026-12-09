#pragma once
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "audit_parser.h"
#include "plan_rules.h"
using namespace std;
using json = nlohmann::json;

// The student's planned courses in memory and in data/plan.json (doc/data-contract.md). Only
// planned courses are stored here; completed and in-progress courses come from the degree audit
// (StudentStore). The rules a change must pass are in plan_rules.h.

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

    // On upload, after dropTaken: copies the courses the audit shows registered (in progress) for a
    // term after `currentTerm` into the plan. A course already planned moves to its registered term
    // (the registration wins). `added` lists the new and moved entries.
    bool importRegistered(const AuditData& audit, const string& currentTerm, vector<PlanEntry>& added,
                          string& error);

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
