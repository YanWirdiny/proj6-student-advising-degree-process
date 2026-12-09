#pragma once
// Shared by plan_rules_test.cpp and plan_store_test.cpp: the real catalog and a small student.
#include <string>
#include <vector>
#include "app.h"
#include "plan_rules.h"

using namespace std;

inline const Courses& catalog() {
    static const AppData app = loadAppData(CATALOG_DIR);   // loaded once for every test
    return app.catalog;
}

// A student in Fall 2026 (the current term):
//   CS110 A and MATH140 B in Fall 2025, CS240 A and CS210 F (failed) in Spring 2026, CS220 in progress.
// Catalog chains used below: CS110 -> CS210 -> CS310 (CS310 also needs CS220, CS240),
// CS220 -> CS420, and the co-requisites CS341 <-> CS341L.
inline AuditData student() {
    AuditData a;
    a.records = {
        { "CS110",   "2025FA", "A", 4, CourseStatus::COMPLETED,   CourseSource::UMB },
        { "MATH140", "2025FA", "B", 4, CourseStatus::COMPLETED,   CourseSource::UMB },
        { "CS240",   "2026SP", "A", 3, CourseStatus::COMPLETED,   CourseSource::UMB },
        { "CS210",   "2026SP", "F", 3, CourseStatus::COMPLETED,   CourseSource::UMB },
        { "CS220",   "2026FA", "",  3, CourseStatus::IN_PROGRESS, CourseSource::UMB },
    };
    return a;
}

inline const string kNow = "2026FA";

inline Placement check(const vector<PlanEntry>& plan, const string& code, const string& term,
                       const string& movingId = "") {
    return checkPlacement(catalog(), student(), plan, code, term, kNow, movingId);
}

// student() plus two registrations for Spring 2027 (after kNow): CS310, and ART104L.
inline AuditData registered() {
    AuditData a = student();   // CS220 in progress in Fall 2026 (now)
    a.records.push_back({ "CS310", "2027SP", "", 3, CourseStatus::IN_PROGRESS, CourseSource::UMB });
    a.records.push_back({ "ART104L", "2027SP", "", 3, CourseStatus::IN_PROGRESS, CourseSource::UMB });
    return a;
}
