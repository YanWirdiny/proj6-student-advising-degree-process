#include "plan_store.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "course_code.h"
#include "terms.h"

using namespace std;

// ---- file format ----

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

// ---- storage ----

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

bool PlanStore::importRegistered(const AuditData& audit, const string& currentTerm, vector<PlanEntry>& added,
                                 string& error) {
    lock_guard<mutex> lock(mutex_);
    vector<PlanEntry> next = entries_;
    int nextId = nextId_;
    vector<PlanEntry> changed;
    int now = termOrder(currentTerm);
    for (const CourseRecord& r : audit.records) {
        if (r.status != CourseStatus::IN_PROGRESS || termOrder(r.term) <= now) continue;
        auto it = find_if(next.begin(), next.end(), [&](const PlanEntry& e) { return e.courseCode == r.code; });
        if (it == next.end()) {
            next.push_back({ "e" + to_string(nextId++), r.code, r.term, false });
            changed.push_back(next.back());
        } else if (it->termId != r.term) {   // planned elsewhere: the registration wins
            it->termId = r.term;
            changed.push_back(*it);
        }
    }
    if (changed.empty()) return true;   // nothing to save
    if (!save(nextId, next, error)) return false;
    entries_ = next;
    nextId_ = nextId;
    added = changed;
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
