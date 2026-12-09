#include "advisor.h"
#include <algorithm>
#include <cmath>
#include <map>
#include "course_code.h"
#include "major.h"

using namespace std;

int RequirementGroupStatus::done() const {
    return static_cast<int>(count_if(items.begin(), items.end(),
        [](const RequirementItemStatus& i) { return i.status == ReqStatus::DONE; }));
}

namespace {

// Lower is better: a done course beats one in progress, which beats one only planned.
int rank(ReqStatus s) { return static_cast<int>(s); }

// One course the student has, with its best status.
struct Taken {
    ReqStatus status;
    double    credits;
};

const map<string, string> kAreaNames = {
    { "AR", "Arts" }, { "HU", "Humanities" }, { "MT", "Mathematics" }, { "NS", "Natural Sciences" },
    { "SB", "Social & Behavioral Sciences" }, { "WC", "World Cultures" }, { "WL", "World Languages" },
};

string areaName(const string& area) {
    auto it = kAreaNames.find(area);
    return it == kAreaNames.end() ? area : it->second;
}

// True when `standing` has reached `from` ("SOPHOMORE"); false when `from` is empty or unknown.
bool waivedAt(ClassStanding standing, const string& from) {
    static const map<string, ClassStanding> kStandings = {
        { "FRESHMAN", ClassStanding::FRESHMAN }, { "SOPHOMORE", ClassStanding::SOPHOMORE },
        { "JUNIOR", ClassStanding::JUNIOR },     { "SENIOR", ClassStanding::SENIOR },
    };
    auto it = kStandings.find(from);
    return it != kStandings.end() && static_cast<int>(standing) >= static_cast<int>(it->second);
}

string join(const vector<string>& parts, const string& sep) {
    string out;
    for (size_t i = 0; i < parts.size(); ++i) out += (i ? sep : "") + parts[i];
    return out;
}

// Works through one student's courses. `majorUsed` keeps a course from counting twice inside
// the major (and gen-ed courses); `distUsed` does the same inside distribution.
class Auditor {
public:
    Auditor(const Student& student, const Courses& catalog, const vector<PlannedCourse>& planned)
        : catalog_(catalog) {
        for (const CourseRecord& r : student.records()) {
            if (r.status == CourseStatus::COMPLETED && !earnsCredit(r.grade)) continue;   // F, W: not taken
            ReqStatus s = r.status == CourseStatus::COMPLETED ? ReqStatus::DONE : ReqStatus::IN_PROGRESS;
            record(r.code, s, r.credits);
        }
        for (const PlannedCourse& p : planned) {
            string code = normalizeCode(p.code);
            if (code.empty() || pool_.count(code)) continue;
            record(code, ReqStatus::PLANNED, p.credits > 0 ? p.credits : creditsOf(code));
        }
    }

    // A required course, or one of several alternatives.
    RequirementItemStatus item(const vector<string>& alternatives) {
        const string* best = nullptr;
        for (const string& code : alternatives) {
            auto it = pool_.find(code);
            if (it == pool_.end() || majorUsed_.count(code)) continue;
            if (!best || rank(it->second.status) < rank(pool_.at(*best).status)) best = &code;
        }
        RequirementItemStatus out;
        out.code = best ? *best : alternatives.front();
        out.title   = titleOf(out.code);
        out.credits = best ? pool_.at(*best).credits : creditsOf(out.code);
        out.status  = best ? pool_.at(*best).status : ReqStatus::REMAINING;
        if (alternatives.size() > 1) out.note = "Any of: " + join(alternatives, ", ");
        if (best) {
            majorUsed_.insert(*best);
            out.evidenceCourseCodes.push_back(*best);

            switch (out.status) {
                case ReqStatus::DONE:
                    out.explanation =
                        "Completed " + *best + " counts toward this requirement.";
                    break;

                case ReqStatus::IN_PROGRESS:
                    out.explanation =
                        *best + " is in progress. This requirement is not yet completed.";
                    break;

                case ReqStatus::PLANNED:
                    out.explanation =
                        *best + " is planned. This requirement is not yet completed.";
                    break;

                case ReqStatus::REMAINING:
                    break;
            }
        } else {
            out.explanation =
                "No available qualifying course was matched. Required: "
                + join(alternatives, " or ") + ".";
        }

        return out;
    }

    // `count` slots filled by unused courses that pass `accept`, best status first.
    template <typename Accept>
    vector<RequirementItemStatus> slots(int count, set<string>& used, Accept accept,
                                        const string& slotCode, const string& slotTitle, const string& note) {
        vector<string> candidates;
        for (const auto& [code, taken] : pool_)
            if (!used.count(code) && accept(code)) candidates.push_back(code);
        stable_sort(candidates.begin(), candidates.end(), [&](const string& a, const string& b) {
            return rank(pool_.at(a).status) < rank(pool_.at(b).status);
        });

        vector<RequirementItemStatus> out;
        for (int i = 0; i < count; ++i) {
            RequirementItemStatus s;
            s.note = note;
            if (i < static_cast<int>(candidates.size())) {
                const string& code = candidates[i];
                used.insert(code);
                s.code = code;
                s.title = titleOf(code);
                s.credits = pool_.at(code).credits;
                s.status = pool_.at(code).status;
                s.evidenceCourseCodes.push_back(code);

                switch (s.status) {
                    case ReqStatus::DONE:
                        s.explanation =
                            "Completed " + code + " fills this requirement slot.";
                        break;

                    case ReqStatus::IN_PROGRESS:
                        s.explanation =
                            code + " is in progress and is assigned to this slot. "
                            "The requirement is not yet completed.";
                        break;

                    case ReqStatus::PLANNED:
                        s.explanation =
                            code + " is planned for this slot. "
                            "The requirement is not yet completed.";
                        break;

                    case ReqStatus::REMAINING:
                        break;
                }
            } else {
                s.code = slotCode;
                s.title = slotTitle;
                s.isPlaceholder = true;
                s.explanation =
                    "No eligible unused course was matched to this slot. "
                    "One qualifying course is still needed under the current evaluation.";
            }
            out.push_back(s);
        }
        return out;
    }

    // A requirement only the degree audit can confirm.
    static RequirementItemStatus auditSlot(const string& code, const string& title, const string& note,
                                           const map<string, ReqStatus>& slotStatus) {
        RequirementItemStatus s;
        s.code = code;
        s.title = title;
        s.note = note;
        s.isPlaceholder = true;
        s.auditOnly = true;
        auto it = slotStatus.find(code);

        if (it == slotStatus.end()) {
            s.status = ReqStatus::REMAINING;
            s.explanation =
                "This requirement cannot be evaluated from course records alone.";

            s.reviewReasons.push_back(
                "No verdict was found in the uploaded degree audit."
            );
        } else {
            s.status = it->second;

            switch (s.status) {
                case ReqStatus::DONE:
                    s.explanation =
                        "The uploaded degree audit reports this requirement as completed.";
                    break;

                case ReqStatus::IN_PROGRESS:
                    s.explanation =
                        "The uploaded degree audit reports this requirement as in progress.";
                    break;

                case ReqStatus::PLANNED:
                    s.explanation =
                        "The supplied audit status marks this requirement as planned.";
                    break;

                case ReqStatus::REMAINING:
                    s.explanation =
                        "The uploaded degree audit reports this requirement as remaining.";
                    break;
            }
        }

        return s;
    }

    bool inList(const vector<string>& list, const string& code) const {
        return find(list.begin(), list.end(), code) != list.end();
    }
    string areaOf(const string& code) const {
        const Course* c = catalog_.find(code);
        return c ? c->distArea : "";
    }

    // Courses counted nowhere else become free electives.
    vector<RequirementItemStatus> leftovers() const {
        vector<RequirementItemStatus> out;
        for (const auto& [code, taken] : pool_) {
            if (majorUsed_.count(code) || distUsed_.count(code)) continue;
            RequirementItemStatus s;
            s.code = code;
            s.title = titleOf(code);
            s.credits = taken.credits;
            s.status = taken.status;
            s.note = "Free elective";
            s.evidenceCourseCodes.push_back(code);

            switch (s.status) {
                case ReqStatus::DONE:
                    s.explanation =
                        "Completed " + code + " is listed as a free elective.";
                    break;

                case ReqStatus::IN_PROGRESS:
                    s.explanation =
                        code + " is in progress and is listed as a free elective.";
                    break;

                case ReqStatus::PLANNED:
                    s.explanation =
                        code + " is planned as a free elective.";
                    break;

                case ReqStatus::REMAINING:
                    break;
            }
            out.push_back(s);
        }
        return out;
    }

    double creditsWithStatus(ReqStatus status) const {
        double total = 0;
        for (const auto& [code, taken] : pool_)
            if (taken.status == status) total += taken.credits;
        return total;
    }

    set<string>& majorUsed() { return majorUsed_; }
    set<string>& distUsed()  { return distUsed_; }

private:
    void record(const string& rawCode, ReqStatus status, double credits) {
        string code = normalizeCode(rawCode);
        auto it = pool_.find(code);
        if (it == pool_.end()) { pool_[code] = { status, credits }; return; }
        if (rank(status) < rank(it->second.status)) it->second.status = status;
        it->second.credits = max(it->second.credits, credits);
    }
    string titleOf(const string& code) const {
        const Course* c = catalog_.find(code);
        return c ? c->name : "";
    }
    double creditsOf(const string& code) const {
        const Course* c = catalog_.find(code);
        return c && c->credits > 0 ? c->credits : 0;
    }

    const Courses&     catalog_;
    map<string, Taken> pool_;        // every course the student has, by code
    set<string>        majorUsed_;
    set<string>        distUsed_;
};

}  // namespace

AuditReport auditStudent(const Student& student, const Courses& catalog, const MajorRules& rules,
                         const vector<DistributionRule>& distributionRules,
                         const vector<PlannedCourse>& planned, const map<string, ReqStatus>& slotStatus) {
    AuditReport report;
    Auditor a(student, catalog, planned);

    // ---- which version of the major ----
    const MajorVersion* version = versionFor(rules, student.info().declaredTerm);
    if (!version && !rules.versions.empty()) {
        version = &rules.versions.front();
        report.warnings.push_back("declared term \"" + student.info().declaredTerm +
                                  "\" unknown; assumed \"" + version->label + "\"");
    }
    if (!version) report.warnings.push_back("no major rules loaded");

    RequirementGroupStatus cs{ "cs", "Major Core (CS)", {} };
    RequirementGroupStatus math{ "math_science", "Mathematics & Science", {} };
    RequirementGroupStatus genEd{ "gen_ed", "General Education", {} };
    RequirementGroupStatus electives{ "elective", "Electives", {} };

    // ---- major: fixed items first, so electives only get what is left ----
    if (version) {
        report.versionId = version->id;
        report.versionLabel = version->label;
        for (const auto& alternatives : version->core) {
            RequirementItemStatus i = a.item(alternatives);
            if (i.code == version->capstone) i.note = i.note.empty() ? "Capstone" : i.note + " · Capstone";
            cs.items.push_back(i);
        }
        for (const auto& alternatives : version->mathScience) math.items.push_back(a.item(alternatives));

        for (int i = 0; i < version->scienceElectives.count; ++i)
            math.items.push_back(Auditor::auditSlot("SCIELEC", "Science Elective", version->scienceElectives.note,
                                                    slotStatus));

        const vector<string>& allowed = version->electives.from;
        for (auto& i : a.slots(version->electives.count, a.majorUsed(),
                               [&](const string& code) { return a.inList(allowed, code); },
                               "CS4XX", "CS Elective", version->electives.note))
            electives.items.push_back(i);
    }

    // ---- general education ----
    for (const auto& alternatives : rules.genEdCourses) genEd.items.push_back(a.item(alternatives));
    for (const RequirementSlot& slot : rules.genEdSlots) {
        RequirementItemStatus item = Auditor::auditSlot(slot.code, slot.title, slot.note, slotStatus);
        // Waived by standing, unless the audit gave its own verdict on this requirement.
        if (!slotStatus.count(slot.code) && waivedAt(student.standing(), slot.waivedFromStanding)) {
            item.status = ReqStatus::DONE;
            item.note = "Waived: past the first year";
            item.explanation =
                "Waived under the configured standing-based rule.";
            item.reviewReasons.clear();
        }
        genEd.items.push_back(item);
    }

    // Distribution: a course may count here even if it also counts for the major (assumption,
    // see warnings), but only once within distribution. Per-area minimums are filled first.
    bool anyRule = false;
    for (const DistributionRule& rule : distributionRules) {
        if (rule.program != rules.distributionProgram) continue;
        anyRule = true;
        int perArea = 0;
        for (const auto& [areaCode, n] : rule.minPerArea) {
            const string area = areaCode;   // lambdas can't capture structured bindings before C++20
            perArea += n;
            for (auto& i : a.slots(n, a.distUsed(), [&](const string& code) { return a.areaOf(code) == area; },
                                   area, areaName(area), rule.note))
                genEd.items.push_back(i);
        }
        vector<string> names;
        for (const string& area : rule.areas) names.push_back(areaName(area));
        for (auto& i : a.slots(max(0, rule.minCourses - perArea), a.distUsed(),
                               [&](const string& code) { return a.inList(rule.areas, a.areaOf(code)); },
                               join(rule.areas, "/"), join(names, " or "), rule.note))
            genEd.items.push_back(i);
    }
    if (!rules.distributionProgram.empty() && !anyRule)
        report.warnings.push_back("no distribution rules found for \"" + rules.distributionProgram + "\"");
    if (anyRule)
        report.warnings.push_back("assumed: a course may count for both the major and a distribution area");

    // ---- free electives: leftover courses, then slots for the credits still missing ----
    for (auto& i : a.leftovers()) electives.items.push_back(i);

    double owned = a.creditsWithStatus(ReqStatus::DONE) + a.creditsWithStatus(ReqStatus::IN_PROGRESS)
                 + a.creditsWithStatus(ReqStatus::PLANNED);
    double stillRequired = 0;
    for (const auto* g : { &cs, &math, &genEd, &electives })
        for (const auto& i : g->items)
            if (i.status == ReqStatus::REMAINING && !i.auditOnly)
                stillRequired += i.credits > 0 ? i.credits : kDefaultCredits;
    int freeSlots = static_cast<int>(ceil(max(0.0, rules.creditsRequired - owned - stillRequired) / kDefaultCredits));
    for (int n = 0; n < freeSlots; ++n) {
        RequirementItemStatus s;
        s.code = "FREE";
        s.title = "Free Elective";
        s.isPlaceholder = true;
        s.note = "Any course, to reach the credits required";
        s.explanation =
            "An estimated free-elective slot toward the total credit requirement. "
            "The estimate assumes 3 credits per unfilled slot.";
        electives.items.push_back(s);
    }

    report.groups = { cs, math, genEd, electives };

    // ---- summary ----
    AuditSummary& sum = report.summary;
    sum.creditsEarned     = student.creditsCompleted();
    sum.creditsInProgress = student.creditsInProgress();
    sum.creditsPlanned    = a.creditsWithStatus(ReqStatus::PLANNED);
    sum.creditsRequired   = rules.creditsRequired;
    sum.gpa               = student.gpa();
    for (const auto& g : report.groups) {
        for (const auto& i : g.items) {
            if (i.status != ReqStatus::DONE) {
                ++sum.requirementsLeft;
            }

            if (i.status == ReqStatus::IN_PROGRESS) {
                ++sum.inProgressCount;
            }

            if (!i.reviewReasons.empty()) {
                ++sum.needsReviewCount;
            }
        }
    }
    return report;
}
