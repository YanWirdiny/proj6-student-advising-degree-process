#pragma once
#include <map>
#include <string>
#include <vector>
#include "advisor.h"
#include "student.h"
using namespace std;

// Reads the text of a UMB degree audit (as produced by `pdftotext -layout`) into plain data.
// Pure function: no files, no PDF handling. See test/fixtures/pseudo-audit_1.txt for the layout.

// A top-level requirement block and the audit's verdict on it ("OK", "NO", "+-").
struct AuditRequirement {
    string    title;    // "WRITING PROFICIENCY COMPLETE"
    ReqStatus status;   // OK -> DONE, +- -> IN_PROGRESS, NO -> REMAINING
};

struct AuditData {
    StudentInfo          info;            // name, schoolId, major, catalogYear, entryTerm, declaredTerm
    string               programCode;     // "CMPSCI-BS"
    vector<CourseRecord> records;         // one per course and term, transfers marked TRANSFER
    map<string, string>  titles;          // course code -> title as printed on the audit

    // The audit's own totals (-1 when not found), used to cross-check the parse.
    double reportedEarned     = -1;
    double reportedInProgress = -1;
    double reportedGpa        = -1;

    vector<AuditRequirement> requirements;  // every OK / NO / +- block, in order
    map<string, ReqStatus>   slotStatus;    // audit-only slots for the Advisor ("WP", "INTSEM", "DV")

    vector<string> warnings;   // things the parser had to guess or skip
};

// Throws nothing. When the text is not a degree audit, `records` is empty and `warnings` says why.
AuditData parseAuditText(const string& text);

// True when the parse found enough to use: a name and at least one course.
bool isUsableAudit(const AuditData& audit);

// Student built from the parsed data; records the Student class rejects become warnings.
Student buildStudent(const AuditData& audit, vector<string>& warnings);

// Compares what the backend computes with the audit's own totals (credits earned, in progress,
// GPA). Returns one message per mismatch; empty when everything agrees.
vector<string> crossCheck(const Student& student, const AuditData& audit);
