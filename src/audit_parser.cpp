#include "audit_parser.h"
#include <cmath>
#include <regex>
#include <set>
#include <sstream>
#include "course_code.h"
#include "terms.h"

using namespace std;

namespace {

// "  26FL   CS 410     3.00   IP     Intro Software Engin"
// "  25SP PHYSIC113    4.00 B+       Fundamentals of Physics I"
// Groups: 1 term, 2 subject, 3 number, 4 credits, 5 grade, 6 title.
const regex kCourseLine(R"(^\s*(\d{2}(?:FL|SP|SU|WR))\s+([A-Z]+)\s*(\d+[A-Z]?)\s+(\d+\.\d{2})\s+(\S+)\s*(.*?)\s*$)");

// "OK               WRITING PROFICIENCY COMPLETE"  /  "+-   DIVERSITY REQUIREMENT"
const regex kVerdictLine(R"(^(OK|NO|\+-)\s{2,}([A-Z][A-Z0-9 /&,'-]*[A-Z])\s*$)");

const regex kPrepared(R"(^\s*Prepared:.*?(\d{6,})\s*$)");
const regex kProgram(R"(Program code:\s*(\S+))");
const regex kCatalog(R"(Catalog year:\s*(\d{4}(?:FL|SP|SU|WR)))");
const regex kEarned(R"(^\s*Earned:\s+([\d.]+)\s+Credits)");
const regex kInProgress(R"(^\s*In-Progress:\s+([\d.]+)\s+Credits)");
// "58.00 >>GPA calc hrs   213.70 >>GPA points   3.684 GPA": the GPA follows the points label.
const regex kGpa(R"(>>GPA points\s+([\d.]+)\s+GPA)");

// Audit requirement titles -> the Advisor's audit-only slot codes (major_requirements.json).
const vector<pair<string, string>> kSlotTitles = {
    { "WRITING PROFICIENCY",  "WP" },
    { "INTERMEDIATE SEMINAR", "INTSEM" },
    { "DIVERSITY",            "DV" },
    { "FIRST YEAR SEMINAR",   "FYS" },
    { "FIRST-YEAR SEMINAR",   "FYS" },
};

string trim(const string& s) {
    size_t b = s.find_first_not_of(" \t\r");
    size_t e = s.find_last_not_of(" \t\r");
    return b == string::npos ? "" : s.substr(b, e - b + 1);
}

ReqStatus verdictStatus(const string& v) {
    if (v == "OK") return ReqStatus::DONE;
    if (v == "+-") return ReqStatus::IN_PROGRESS;
    return ReqStatus::REMAINING;
}

// One course line -> record. Grades: IP = in progress; T + letter (TA-, TB+) or TR = transfer
// (credit, no GPA points, stored as "T"); anything else is a UMB grade (A-, B, P, F, W...).
CourseRecord toRecord(const smatch& m) {
    CourseRecord r;
    r.code    = normalizeCode(m[2].str() + m[3].str());
    r.term    = termFromAudit(m[1].str());
    r.credits = stod(m[4].str());
    string grade = m[5].str();
    if (grade == "IP") {
        r.status = CourseStatus::IN_PROGRESS;
        r.grade  = "";
    } else if (grade.size() >= 2 && grade[0] == 'T') {
        r.status = CourseStatus::COMPLETED;
        r.source = CourseSource::TRANSFER;
        r.grade  = "T";
    } else {
        r.status = CourseStatus::COMPLETED;
        r.grade  = grade;
    }
    return r;
}

}  // namespace

AuditData parseAuditText(const string& text) {
    AuditData audit;
    vector<string> lines;
    {
        istringstream in(text);
        for (string line; getline(in, line); ) lines.push_back(line);
    }

    set<pair<string, string>> seen;          // (code, term) already recorded
    bool afterPrepared = false, inProgramTitle = false;
    vector<string> programTitle;
    smatch m;

    for (const string& line : lines) {
        // ---- header ----
        if (regex_match(line, m, kPrepared)) {
            audit.info.schoolId = m[1];
            afterPrepared = true;
            continue;
        }
        if (afterPrepared) {                              // the line after "Prepared:" is the name
            audit.info.name = trim(line);
            afterPrepared = false;
            continue;
        }
        if (regex_search(line, m, kProgram)) {
            audit.programCode = m[1];
            if (regex_search(line, m, kCatalog)) {
                audit.info.catalogYear  = termFromAudit(m[1]);
                audit.info.declaredTerm = audit.info.catalogYear;   // the audit has no declaration term
            }
            inProgramTitle = true;                        // centred title lines follow
            continue;
        }
        if (inProgramTitle) {
            if (line.find("THIS DEGREE AUDIT REPORT") != string::npos) inProgramTitle = false;
            else if (!trim(line).empty()) programTitle.push_back(trim(line));
            continue;
        }

        // ---- totals: the first occurrence is the general university block ----
        if (audit.reportedEarned < 0 && regex_search(line, m, kEarned)) audit.reportedEarned = stod(m[1]);
        if (audit.reportedInProgress < 0 && regex_search(line, m, kInProgress)) audit.reportedInProgress = stod(m[1]);
        if (audit.reportedGpa < 0 && regex_search(line, m, kGpa)) audit.reportedGpa = stod(m[1]);

        // ---- requirement verdicts ----
        if (regex_match(line, m, kVerdictLine)) {
            AuditRequirement req{ m[2], verdictStatus(m[1]) };
            audit.requirements.push_back(req);
            for (const auto& [title, slot] : kSlotTitles)
                if (req.title.find(title) != string::npos) audit.slotStatus[slot] = req.status;
            continue;
        }

        // ---- course lines ----
        if (regex_match(line, m, kCourseLine)) {
            CourseRecord r = toRecord(m);
            if (r.code.empty() || r.term.empty()) {
                audit.warnings.push_back("skipped unreadable course line: " + trim(line));
                continue;
            }
            if (!seen.insert({ r.code, r.term }).second) continue;   // listed again in another section
            audit.titles.emplace(r.code, m[6].str());
            audit.records.push_back(r);
        }
    }

    // Major as printed ("COMPUTER SCIENCE", "BACHELOR OF SCIENCE").
    for (size_t i = 0; i < programTitle.size(); ++i)
        audit.info.major += (i ? ", " : "") + programTitle[i];

    // First term taken at UMB (transfers were taken elsewhere).
    for (const CourseRecord& r : audit.records)
        if (r.source == CourseSource::UMB &&
            (audit.info.entryTerm.empty() || termOrder(r.term) < termOrder(audit.info.entryTerm)))
            audit.info.entryTerm = r.term;

    audit.info.auditCredits = max(0.0, audit.reportedEarned);

    if (audit.info.name.empty())         audit.warnings.push_back("student name not found");
    if (audit.info.catalogYear.empty())  audit.warnings.push_back("catalog year not found");
    if (audit.records.empty())           audit.warnings.push_back("no course lines found: is this a UMB degree audit?");
    if (!audit.info.catalogYear.empty())
        audit.warnings.push_back("the audit does not show when the major was declared; using catalog year " +
                                 termLabel(audit.info.catalogYear) + " to choose the major version");
    return audit;
}

bool isUsableAudit(const AuditData& audit) {
    return !audit.info.name.empty() && !audit.records.empty();
}

Student buildStudent(const AuditData& audit, vector<string>& warnings) {
    Student student(audit.info);
    for (const CourseRecord& r : audit.records)
        if (!student.addRecord(r))
            warnings.push_back("could not add " + r.code + " (" + r.term + ")");
    return student;
}

vector<string> crossCheck(const Student& student, const AuditData& audit) {
    vector<string> out;
    auto compare = [&](const string& what, double ours, double theirs, double tolerance) {
        if (theirs < 0) { out.push_back("the audit's " + what + " total was not found"); return; }
        if (fabs(ours - theirs) > tolerance) {
            ostringstream msg;
            msg << what << " differ: computed " << ours << ", the audit says " << theirs;
            out.push_back(msg.str());
        }
    };
    compare("credits earned", student.creditsCompleted(), audit.reportedEarned, 0.01);
    compare("credits in progress", student.creditsInProgress(), audit.reportedInProgress, 0.01);
    compare("GPA", student.gpa(), audit.reportedGpa, 0.001);   // the audit truncates (3.6845 -> 3.684)
    return out;
}
