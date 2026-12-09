#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>
#include "courses.h"
#include "student.h"
#include "types.h"
using namespace std;

// The Advisor compares a student's courses (completed, in progress, planned) with the degree
// rules and reports the status of every requirement. Plain logic: no files, no HTTP.

enum class ReqStatus { DONE, IN_PROGRESS, PLANNED, REMAINING };

// A course the student intends to take (from the plan, not the audit).
struct PlannedCourse {
    string code;
    string term;          // "2027SP"
    double credits = 0;   // 0 = from the catalog; set for courses outside it (e.g. a registration from the audit)
};

struct RequirementItemStatus {
    string    code;                  // course code, or slot code ("CS4XX", "AR", "FYS") when isPlaceholder
    string    title;
    double    credits       = 0;     // 0 = unknown
    ReqStatus status        = ReqStatus::REMAINING;
    bool      isPlaceholder = false;
    bool      auditOnly     = false; // can only be confirmed by the degree audit, not by course data
    string    note;
    string explanation;
    vector<string> evidenceCourseCodes;
    vector<string> reviewReasons;
};

struct RequirementGroupStatus {
    string                        id;     // "cs", "math_science", "gen_ed", "elective"
    string                        name;   // "Major Core (CS)", ...
    vector<RequirementItemStatus> items;

    int done() const;
    int total() const { return static_cast<int>(items.size()); }
};

struct AuditSummary {
    double creditsEarned     = 0;
    double creditsInProgress = 0;
    double creditsPlanned    = 0;
    double creditsRequired   = 0;
    double gpa               = -1;   // -1 = no graded UMB credit yet
    int    requirementsLeft  = 0;    // items not done (in progress and planned included)
    int    inProgressCount   = 0;
    int needsReviewCount = 0;
};

struct AuditReport {
    string                         versionId;      // major version applied
    string                         versionLabel;
    vector<RequirementGroupStatus> groups;         // cs, math_science, gen_ed, elective
    AuditSummary                   summary;
    vector<string>                 warnings;       // assumptions the report had to make
};

// Credits assumed for a requirement whose course is not chosen yet (most UMB courses are 3).
constexpr double kDefaultCredits = 3;

// `slotStatus`: what the degree audit says about requirements course data can't check,
// by slot code ("WP" -> DONE, "DV" -> IN_PROGRESS). Slots not listed stay REMAINING.
AuditReport auditStudent(const Student& student,
                         const Courses& catalog,
                         const MajorRules& rules,
                         const vector<DistributionRule>& distributionRules,
                         const vector<PlannedCourse>& planned = {},
                         const map<string, ReqStatus>& slotStatus = {});
