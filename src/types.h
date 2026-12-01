#pragma once
#include <string>
#include <utility>
#include <vector>

// Bucket a course falls into for the CS major.
enum class CourseCategory {
    CS,             // any CS-prefixed course
    GEN_ED,         // English and any other non-CS course without a distribution area
    DISTRIBUTION    // course carrying an AR/HU/MT/NS/SB/WC/WL designation (Math -> MT, Physics -> NS)
};

// One catalog course. Plain data: the catalog (Courses) keeps codes normalized and unique.
// Field order matters: the scraper builds these as { code, category, distArea }.
struct Course {
    std::string              code;                              // e.g. "CS110", "MATH140", "ENGL101"
    CourseCategory           category = CourseCategory::GEN_ED;
    std::string              distArea;   // distribution code ("MT", "HU", ...) or empty. A CS course
                                         // may carry one too: CS110 is CS and counts toward MT.
    std::string              name;       // e.g. "Introduction to Computing"; empty when unknown
    double                   credits = 0;  // 0 = unknown
    std::vector<std::string> prereqs;    // must be completed BEFORE the term, e.g. {"CS210", "CS220"}
    std::vector<std::string> coreqs;     // may be taken in the same term or earlier, e.g. {"CS341L"}
    std::string              note;       // rules not modelled above, shown to the student as-is
};

// One item of the general education program, e.g. "Two courses in writing and composition".
struct GenEdRequirement {
    std::string              phase;     // "first_year", "middle" or "capstone"
    std::string              text;      // requirement as written on the page
    std::vector<std::string> courses;   // course codes named in the text, e.g. "ENGL101"
    std::vector<std::string> areas;     // distribution codes named in the text, e.g. "AR"
};

// A course approved for one distribution area, from the courses.umb.edu search.
struct DistributionCourse {
    std::string code;    // e.g. "PHIL100"
    std::string title;   // e.g. "Introduction to Philosophy"
    std::string area;    // e.g. "HU"
};

// A distribution area as described on the distribution requirement page.
struct DistributionArea {
    std::string              name;      // e.g. "Arts and Humanities"
    std::vector<std::string> codes;     // e.g. {"AR", "HU"}
    std::vector<std::string> outcomes;  // learning goals listed under the area
};

// How many distribution courses one program needs from a pool of areas.
struct DistributionRule {
    std::string                              program;      // e.g. "BS (CLASM)"
    std::vector<std::string>                 areas;        // codes that count toward the rule
    int                                      minCourses;
    std::vector<std::pair<std::string, int>> minPerArea;   // e.g. {"NS", 1}
    std::string                              note;         // constraints not modelled above
};

// "Pick `count` courses from this list" (CS electives, science electives).
struct ElectiveRule {
    int                      count = 0;
    std::vector<std::string> from;       // allowed codes; empty = described only by `note`
    std::string              note;
};

// One version of the major's requirements. Each core / math-science item is a list of
// alternatives: {"CS451", "CS651"} is satisfied by either course.
struct MajorVersion {
    std::string                           id;              // "cs_bs_2023"
    std::string                           label;           // "Declared Spring 2023 or later"
    std::string                           declaredFrom;    // applies when declared in/after this term ("" = no lower bound)
    std::string                           declaredBefore;  // applies when declared before this term ("" = no upper bound)
    std::vector<std::vector<std::string>> core;
    std::string                           capstone;
    ElectiveRule                          electives;
    std::vector<std::vector<std::string>> mathScience;
    ElectiveRule                          scienceElectives;
};

// A requirement that course data cannot check (First-Year Seminar, Diversity, ...);
// the degree audit confirms it.
struct RequirementSlot {
    std::string code;    // "FYS"
    std::string title;   // "First-Year Seminar"
    std::string note;
    std::string waivedFromStanding;   // "SOPHOMORE": waived from that standing on; "" = never waived
};

// major_requirements.json: rules for one program, with its versions.
struct MajorRules {
    std::string               program;              // "Computer Science, B.S."
    double                    creditsRequired = 0;
    int                       minUpperLevelAtUmb = 0;
    std::string               upperLevelNote;
    double                    minMajorGpa = 0;
    std::string               majorGpaNote;
    std::vector<MajorVersion> versions;

    // General education for this program (same for every version).
    std::string                           distributionProgram;  // which DistributionRule program applies
    std::vector<std::vector<std::string>> genEdCourses;         // e.g. {{"ENGL101"}, {"ENGL102"}}
    std::vector<RequirementSlot>          genEdSlots;
};
