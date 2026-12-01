#pragma once
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "audit_parser.h"
using namespace std;
using json = nlohmann::json;

// The current student, as parsed from the last uploaded degree audit. Kept in memory and in a
// JSON file (default data/student.json, git-ignored) so a server restart keeps it. The PDF itself
// is never stored. Thread-safe: HTTP requests run on several threads.
class StudentStore {
public:
    explicit StudentStore(const string& path) : path_(path) {}

    // Reads the file if it exists. A missing file is not an error (no audit uploaded yet).
    bool load(vector<string>& errors);

    bool                 set(const AuditData& audit, string& error);   // replace + save
    bool                 clear(string& error);                         // forget + delete file
    optional<AuditData>  get() const;

private:
    string              path_;
    mutable mutex       mutex_;
    optional<AuditData> audit_;
};

// Full AuditData <-> JSON, for the file. Throws json::exception on malformed input.
json      auditToJson(const AuditData& audit);
AuditData auditFromJson(const json& j);

// Shared enum <-> text helpers, also used by the API responses.
string    statusName(ReqStatus status);   // "done", "in_progress", "planned", "remaining"
ReqStatus statusFromName(const string& name);
