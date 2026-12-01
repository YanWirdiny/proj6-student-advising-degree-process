#include "student_store.h"
#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace std;

string statusName(ReqStatus status) {
    switch (status) {
        case ReqStatus::DONE:        return "done";
        case ReqStatus::IN_PROGRESS: return "in_progress";
        case ReqStatus::PLANNED:     return "planned";
        case ReqStatus::REMAINING:   return "remaining";
    }
    return "remaining";
}

ReqStatus statusFromName(const string& name) {
    if (name == "done")        return ReqStatus::DONE;
    if (name == "in_progress") return ReqStatus::IN_PROGRESS;
    if (name == "planned")     return ReqStatus::PLANNED;
    return ReqStatus::REMAINING;
}

static string sourceName(CourseSource s) {
    switch (s) {
        case CourseSource::UMB:      return "UMB";
        case CourseSource::TRANSFER: return "TRANSFER";
        case CourseSource::AP:       return "AP";
    }
    return "UMB";
}

static CourseSource sourceFromName(const string& s) {
    if (s == "TRANSFER") return CourseSource::TRANSFER;
    if (s == "AP")       return CourseSource::AP;
    return CourseSource::UMB;
}

json auditToJson(const AuditData& a) {
    json records = json::array();
    for (const CourseRecord& r : a.records)
        records.push_back({ { "code", r.code }, { "term", r.term }, { "grade", r.grade }, { "credits", r.credits },
                            { "status", r.status == CourseStatus::COMPLETED ? "COMPLETED" : "IN_PROGRESS" },
                            { "source", sourceName(r.source) } });
    json requirements = json::array();
    for (const AuditRequirement& q : a.requirements)
        requirements.push_back({ { "title", q.title }, { "status", statusName(q.status) } });
    json slots = json::object();
    for (const auto& [code, status] : a.slotStatus) slots[code] = statusName(status);

    return {
        { "info", { { "name", a.info.name }, { "schoolId", a.info.schoolId }, { "major", a.info.major },
                    { "catalogYear", a.info.catalogYear }, { "entryTerm", a.info.entryTerm },
                    { "auditCredits", a.info.auditCredits }, { "declaredTerm", a.info.declaredTerm } } },
        { "programCode", a.programCode },
        { "records", records },
        { "titles", a.titles },
        { "reported", { { "earned", a.reportedEarned }, { "inProgress", a.reportedInProgress }, { "gpa", a.reportedGpa } } },
        { "requirements", requirements },
        { "slotStatus", slots },
        { "warnings", a.warnings },
    };
}

AuditData auditFromJson(const json& j) {
    AuditData a;
    const json& info = j.at("info");
    a.info.name         = info.at("name");
    a.info.schoolId     = info.at("schoolId");
    a.info.major        = info.at("major");
    a.info.catalogYear  = info.at("catalogYear");
    a.info.entryTerm    = info.at("entryTerm");
    a.info.auditCredits = info.at("auditCredits");
    a.info.declaredTerm = info.at("declaredTerm");
    a.programCode       = j.at("programCode");
    for (const json& r : j.at("records")) {
        CourseRecord c;
        c.code    = r.at("code");
        c.term    = r.at("term");
        c.grade   = r.at("grade");
        c.credits = r.at("credits");
        c.status  = r.at("status") == "COMPLETED" ? CourseStatus::COMPLETED : CourseStatus::IN_PROGRESS;
        c.source  = sourceFromName(r.at("source"));
        a.records.push_back(c);
    }
    a.titles             = j.at("titles").get<map<string, string>>();
    a.reportedEarned     = j.at("reported").at("earned");
    a.reportedInProgress = j.at("reported").at("inProgress");
    a.reportedGpa        = j.at("reported").at("gpa");
    for (const json& q : j.at("requirements"))
        a.requirements.push_back({ q.at("title"), statusFromName(q.at("status")) });
    for (const auto& [code, status] : j.at("slotStatus").items())
        a.slotStatus[code] = statusFromName(status);
    a.warnings = j.at("warnings").get<vector<string>>();
    return a;
}

bool StudentStore::load(vector<string>& errors) {
    lock_guard<mutex> lock(mutex_);
    ifstream in(path_);
    if (!in) return true;   // nothing uploaded yet
    try {
        json j;
        in >> j;
        audit_ = auditFromJson(j);
        return true;
    } catch (const json::exception& e) {
        errors.push_back("cannot read " + path_ + ": " + e.what());
        return false;
    }
}

bool StudentStore::set(const AuditData& audit, string& error) {
    lock_guard<mutex> lock(mutex_);
    // Write a temporary file, then rename: a crash never leaves a half-written student file.
    error_code ec;
    filesystem::path target(path_);
    if (target.has_parent_path()) filesystem::create_directories(target.parent_path(), ec);
    string tmp = path_ + ".tmp";
    {
        ofstream out(tmp);
        if (!out) { error = "cannot write " + tmp; return false; }
        out << auditToJson(audit).dump(2) << "\n";
        if (!out) { error = "cannot write " + tmp; return false; }
    }
    if (rename(tmp.c_str(), path_.c_str()) != 0) { error = "cannot save " + path_; return false; }
    audit_ = audit;
    return true;
}

bool StudentStore::clear(string& error) {
    lock_guard<mutex> lock(mutex_);
    error_code ec;
    filesystem::remove(path_, ec);
    if (ec) { error = "cannot delete " + path_; return false; }
    audit_.reset();
    return true;
}

optional<AuditData> StudentStore::get() const {
    lock_guard<mutex> lock(mutex_);
    return audit_;
}
