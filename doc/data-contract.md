# Data Contract: UMB Degree Advising

## Executive summary
This document is the agreement between the parts of the UMB Degree Advising project that produce
data and the parts that consume it. It describes every data asset that crosses a boundary: the
catalog files written by the scraper and by the team, the student data extracted from an uploaded
degree audit, and the HTTP API that the C++ backend serves to the web frontend.

For each asset the contract gives an example, the definition of every key, the quality rules the
producer enforces, and the service levels a consumer can rely on. Code and this document must agree:
when one changes, the other changes in the same branch.

## Table of contents
* [Contract information](#contract-information)
* [Notes](#notes)
* [Data assets and lineage](#data-assets-and-lineage)
* [Ownership and consumers](#ownership-and-consumers)
* [Glossary](#glossary)
* [Catalog files](#catalog-files)
  * [cs_courses.json](#cs_coursesjson)
  * [gen_ed_requirements.json](#gen_ed_requirementsjson)
  * [course_details.json](#course_detailsjson)
  * [major_requirements.json](#major_requirementsjson)
* [Student files](#student-files)
  * [data/student.json](#datastudentjson)
  * [data/plan.json](#dataplanjson)
* [HTTP API](#http-api)
  * [API conventions](#api-conventions)
  * [Errors](#errors)
  * [Shared types](#shared-types)
  * [Endpoints](#endpoints)
* [Data quality rules](#data-quality-rules)
* [Service levels](#service-levels)
* [Security and privacy](#security-and-privacy)
* [Known gaps](#known-gaps)
* [Change management](#change-management)

## Contract information

```YAML
name: UMB Degree Advising data contract
version: 1.0.0                # semantic versioning, see Change management
status: active                # parts marked "Planned" are agreed but not implemented
domain: student advising
product: advisor (C++ backend + web frontend)
repository: proj6-student-advising-degree-process
lastUpdated: 2026-11-30
```

|Key|Required|Description|
| --- | --- | --- |
|name|Yes|Name of the contract.|
|version|Yes|Version of this document. A change to a key, a type or a rule increases it (see [Change management](#change-management)).|
|status|Yes|`active` while the project uses it. Individual sections carry their own status: **Implemented** (the code does it today) or **Planned** (agreed, not built).|
|domain|Yes|Business area the data belongs to.|
|product|Yes|The software that produces and consumes the data.|
|repository|Yes|Where the code and this document live.|
|lastUpdated|Yes|Date of the last change to this document.|

## Notes
* **Status of a section.** Every asset and endpoint is marked **Implemented** or **Planned**. A
  Planned item describes the agreed shape so both sides can build against it; nothing serves it yet.
* **Empty means unknown.** In data files an empty string, an empty list or `0` credits means "not
  known", never "none". Loading never replaces a known value with an empty one.
* **One owner per file.** Each file is written by exactly one producer. Everyone else only reads it.
* **Problems do not stop loading.** The backend collects every data problem as a message and keeps
  loading the rest. The messages are visible at `GET /api/health` in `dataErrors`.
* **Sample values** in the examples are real values from the catalog and from the synthetic
  pseudo-audit in `test/fixtures/`. They are illustrative; the files themselves are the reference.

## Data assets and lineage
Data flows in one direction, from its sources to the student's screen.

```
 UMB web pages ──► scraper ──► catalog/cs_courses.json ─────────────┐
                           └─► catalog/gen_ed_requirements.json ────┤
 team (by hand) ─────────────► catalog/course_details.json ─────────┤ loaded once at startup
 team (by hand) ─────────────► catalog/major_requirements.json ─────┤
                                                                     ▼
 degree audit PDF ──upload──► advisor server ──► data/student.json   C++ backend (catalog, Advisor)
 (from WISER)                 (PDF not kept)                         │
                                                                     ▼
                                                          HTTP API (JSON) ──► web frontend
```

|Asset|Kind|Producer|Consumers|Status|
| --- | --- | --- | --- | --- |
|`catalog/cs_courses.json`|file|scraper|backend loader|Implemented|
|`catalog/gen_ed_requirements.json`|file|scraper|backend loader|Implemented|
|`catalog/course_details.json`|file|team, by hand|backend loader|Implemented|
|`catalog/major_requirements.json`|file|team, by hand|backend loader|Implemented|
|`data/student.json`|file|`advisor` server, from the uploaded audit|`advisor` server|Implemented|
|`data/plan.json`|file|`advisor` server|`advisor` server|Planned|
|HTTP API|JSON over HTTP|`advisor` server|web frontend|Implemented, except plan endpoints (Planned)|

Load order at startup: `loadCourses`, `loadCourseDetails`, `checkCourseReferences`, `loadGenEd`,
`loadDistributionRules`, `checkLinks`, `loadMajorRules`, `checkMajorReferences`. Course details
are applied after the scraped files so that hand-maintained titles, credits and prerequisites are
added to the scraped courses.

## Ownership and consumers

|Role|Who|Responsibility|
| --- | --- | --- |
|Producer: scraper|`src/scraper`, the `scraper` program|Rewrites `cs_courses.json` and `gen_ed_requirements.json` on every run. Never writes any other file.|
|Producer: catalog maintainers|the project team|Edit `course_details.json` and `major_requirements.json` by hand, from the department and catalog pages.|
|Producer: student data|the `advisor` server|Writes `data/student.json` from an uploaded audit, and later `data/plan.json`.|
|Producer: API|the `advisor` server (`src/server`)|Serves every endpoint in [HTTP API](#http-api).|
|Consumer: frontend|`web/` (Vite + TypeScript)|Builds the pages from the API. Mirrors the shared types in `web/src/types.ts`.|
|Steward|the project team|Keeps this document in sync with the code (see [Change management](#change-management)).|

|Persona|Depends on this contract for|
| --- | --- |
|Student|Seeing completed and remaining requirements, and planning future terms.|
|Academic advisor|Reviewing a student's progress from the same numbers the student sees.|
|Developer|Building the backend and frontend independently against one agreed shape.|

## Glossary

|Term|Definition|
| --- | --- |
|Course code|Canonical identifier of a course: upper-case subject followed directly by the number and suffix, no space. Examples: `CS310`, `MATH140`, `CS285L`, `PHIL207G`. Produced by `normalizeCode`, which accepts spellings such as `cs 310` or `Math 140`. Data and API always use the canonical form; the frontend inserts a space for display only (`CS 310`).|
|Subject|The letters of a course code: `CS`, `MATH`, `PHYSIC`.|
|Term id|Six characters: four-digit year and season. Seasons in calendar order: `WI` (winter), `SP` (spring), `SU` (summer), `FA` (fall). Example: `2026FA`.|
|Audit term|The term format printed on a degree audit: two-digit year (`26FL`) on course lines, four-digit year (`2024FL`) for the catalog year; seasons `FL`, `WR`, `SP`, `SU`. Converted to a term id on import (`26FL` becomes `2026FA`, `WR` becomes `WI`).|
|Academic year|Starts in the fall. `2026FA`, `2027WI`, `2027SP` and `2027SU` all belong to academic year 2026, written `2026–27`.|
|Area code|Distribution area: `AR` Arts, `HU` Humanities, `MT` Mathematics, `NS` Natural Sciences, `SB` Social and Behavioral Sciences, `WC` World Cultures, `WL` World Languages.|
|Category|Catalog classification of a course: `CS`, `GEN_ED` or `DISTRIBUTION`. A property of the course.|
|Group|Requirement group a course fills for one student: `cs`, `math_science`, `gen_ed`, `elective`. Computed by the Advisor; CS446 is `cs` for a student whose major requires it and `elective` for one using it as an elective.|
|Requirement item|One line of a degree requirement: a course, a choice between courses, or a placeholder slot.|
|Placeholder slot|A requirement item that stands for "some course of this kind" rather than a real course: `CS4XX` (CS elective), `FREE` (free elective), a distribution area (`AR`, or several joined by `/` such as `MT/NS`), or an audit-only requirement. Never looked up in the catalog.|
|Audit-only requirement|A requirement that course data cannot check and the degree audit confirms: `FYS` (First-Year Seminar), `INTSEM` (Intermediate Seminar), `DV` (Diversity), `WP` (Writing Proficiency), `SCIELEC` (science elective, pre-2023 major).|
|Status|Progress of a requirement item or course: `done`, `in_progress`, `planned`, `remaining`.|
|Standing|Class standing from completed credits: Freshman (under 30), Sophomore (30), Junior (60), Senior (90).|
|Catalog year|The catalog edition a student follows, printed on the audit.|
|Declared term|The term the student declared the CS major. Selects the major version. Not printed on the audit; the catalog year is used instead.|
|Major version|One edition of the CS major's rules. Two exist: declared before Spring 2023, and declared Spring 2023 or later.|
|Advisor|The backend component (`src/advisor`) that compares a student's courses with the degree rules and reports the status of every requirement.|

## Catalog files
The four catalog files live in `catalog/`. The `advisor` server reads them from there at startup
(`--data catalog`, the default); a change takes effect on the next start.

### cs_courses.json
**Status:** Implemented. **Producer:** scraper. **Rewritten** on every scraper run.

#### Example

```JSON
{
  "cs_courses":           ["CS110", "CS210", "CS285L"],
  "gen_ed_courses":       ["ENGL101", "ENGL102"],
  "distribution_courses": [ { "code": "MATH140", "area": "MT" },
                            { "code": "PHYSIC113", "area": "NS" } ]
}
```

#### Definitions

|Key|Type|Required|Description|
| --- | --- | --- | --- |
|cs_courses|array of course code|Yes|Courses of the CS major. Each becomes a course with category `CS`.|
|gen_ed_courses|array of course code|Yes|General education courses named by the CS pages. Category `GEN_ED`.|
|distribution_courses|array of object|Yes|Courses the CS pages place in a distribution area. Category `DISTRIBUTION`.|
|distribution_courses.code|course code|Yes|The course.|
|distribution_courses.area|area code|Yes|Its distribution area.|

### gen_ed_requirements.json
**Status:** Implemented. **Producer:** scraper. **Rewritten** on every scraper run.

#### Example

```JSON
{
  "gen_ed": [
    { "phase": "first_year",
      "text": "Two courses in writing and composition (English 101, English 102)",
      "courses": ["ENGL101", "ENGL102"], "areas": [] }
  ],
  "distribution_areas": [
    { "name": "Arts and Humanities", "codes": ["AR", "HU"], "outcomes": ["develop an informed appreciation of ..."],
      "courses": [ { "code": "PHIL100", "title": "Introduction to Philosophy", "area": "HU" } ] }
  ],
  "distribution_rules": [
    { "program": "BS (Liberal Arts, Science & Math)", "areas": ["AR", "HU"], "min_courses": 2,
      "min_per_area": { "AR": 1, "HU": 1 }, "note": "" }
  ]
}
```

#### Definitions

|Key|Type|Required|Description|
| --- | --- | --- | --- |
|gen_ed|array of object|Yes|General education requirements as written on the UMB page.|
|gen_ed.phase|string|Yes|`first_year`, `middle` or `capstone`.|
|gen_ed.text|string|Yes|The requirement as written. An entry without text is rejected.|
|gen_ed.courses|array of course code|Yes|Courses named in the text. Normalized on load.|
|gen_ed.areas|array of area code|Yes|Areas named in the text.|
|distribution_areas|array of object|Yes|Distribution areas and the courses approved for each.|
|distribution_areas.name|string|Yes|Area name, e.g. "Arts and Humanities".|
|distribution_areas.codes|array of area code|Yes|Codes of the area.|
|distribution_areas.outcomes|array of string|No|Learning goals. Read by the scraper only; the backend ignores them.|
|distribution_areas.courses|array of object|Yes|Approved courses. Each becomes a course with category `DISTRIBUTION`, its `title` as name and its `area`.|
|distribution_rules|array of object|Yes|How many distribution courses each program needs.|
|distribution_rules.program|string|Yes|Program name. The CS major uses `BS (Liberal Arts, Science & Math)` (set in `major_requirements.json`).|
|distribution_rules.areas|array of area code|Yes|Areas that count toward the rule.|
|distribution_rules.min_courses|integer|Yes|Courses needed in total. A rule without it is rejected.|
|distribution_rules.min_per_area|object|No|Minimum per area, e.g. `{ "AR": 1, "HU": 1 }`.|
|distribution_rules.note|string|No|Constraints not modelled, e.g. "Any math course must be Calculus II or higher". Shown to the student.|

### course_details.json
**Status:** Implemented. **Producer:** the team, by hand. The scraper never writes it.

#### Example

```JSON
{
  "_meta": {
    "source": "cs.umb.edu/academics/courses and courses.umb.edu, checked 2026-11-26",
    "prereqRules": ["prereqs = courses that must be completed BEFORE the term (AND list)", "..."]
  },
  "courses": [
    { "code": "CS310", "category": "CS", "area": "", "title": "Advanced Data Structures and Algorithms",
      "credits": 3, "prereqs": ["CS210", "CS220", "CS240"], "coreqs": [],
      "note": "CS210 and CS220 with C- or better; MATH320 can replace CS220" },
    { "code": "CS341L", "category": "CS", "area": "", "title": "Computer Architecture and Organization Lab",
      "credits": 1, "prereqs": [], "coreqs": ["CS341"], "note": "Lab taken together with CS341" }
  ]
}
```

#### Definitions

|Key|Type|Required|Description|
| --- | --- | --- | --- |
|_meta|object|No|Where the data came from and how it was simplified. Not loaded.|
|courses|array of object|Yes|One entry per course. Merged into the catalog after the scraped files.|
|courses.code|course code|Yes|The course. A course listed only here (e.g. `CS341L`) is added to the catalog.|
|courses.category|string|Yes|`CS`, `GEN_ED` or `DISTRIBUTION`. Any other value rejects the entry.|
|courses.area|area code or `""`|No|`""` means unknown and keeps the scraped area.|
|courses.title|string|No|Course title.|
|courses.credits|number|No|Credits, 0 or more. A negative or non-numeric value rejects the entry.|
|courses.prereqs|array of course code|No|Courses that must be completed **before** the term. All of them are required (AND). Alternatives ("CS110 or CS/IT 115L") are collapsed to the standard path and described in `note`.|
|courses.coreqs|array of course code|No|Courses taken in the **same term or earlier**.|
|courses.note|string|No|Rules not modelled: alternatives, minimum grades, instructor permission. Shown to the student as written.|

### major_requirements.json
**Status:** Implemented. **Producer:** the team, by hand, from https://www.cs.umb.edu/cs_bs.

#### Example

```JSON
{
  "program": "Computer Science, B.S.",
  "credits_required": 120,
  "min_upper_level_at_umb": 6,
  "upper_level_note": "At least six 300-, 400- or 600-level CS or MATH courses must be taken at UMass Boston.",
  "min_major_gpa": 2.0,
  "major_gpa_note": "C average (2.0) in all major courses; only UMass Boston courses are averaged.",
  "gen_ed": {
    "distribution_program": "BS (Liberal Arts, Science & Math)",
    "courses": [["ENGL101"], ["ENGL102"]],
    "slots": [
      { "code": "FYS", "title": "First-Year Seminar",
        "note": "A 100-level G course or a 187/188S Science Gateway Seminar",
        "waived_from_standing": "SOPHOMORE" },
      { "code": "WP", "title": "Writing Proficiency", "note": "Writing Proficiency Requirement" }
    ]
  },
  "versions": [
    { "id": "cs_bs_2023", "label": "Declared Spring 2023 or later",
      "declared_from": "2023SP", "declared_before": "",
      "core": [ ["CS110"], ["CS210"], ["CS446"], ["CS449"], ["CS451", "CS651"] ],
      "capstone": "CS410",
      "electives": { "count": 2, "from": ["CS411", "CS430", "CS450"],
                     "note": "Independent study may replace one elective with prior permission." },
      "math_science": [ ["MATH140"], ["MATH141"], ["PHYSIC113"], ["PHYSIC181"] ],
      "science_electives": { "count": 0, "note": "" } }
  ]
}
```

#### Definitions

|Key|Type|Required|Description|
| --- | --- | --- | --- |
|program|string|Yes|Program name shown to the student.|
|credits_required|number|Yes|Credits needed to be eligible to graduate: 120. Confirmed by the team; not stated on the department page.|
|min_upper_level_at_umb|integer|No|Upper-level CS or MATH courses that must be taken at UMB. Loaded; **not enforced yet**.|
|upper_level_note|string|No|The rule as written.|
|min_major_gpa|number|No|Minimum GPA in major courses. Loaded; **not enforced yet**.|
|major_gpa_note|string|No|The rule as written.|
|gen_ed|object|Yes|General education, the same for every version.|
|gen_ed.distribution_program|string|Yes|Which `distribution_rules.program` in `gen_ed_requirements.json` applies.|
|gen_ed.courses|array of item|Yes|Required general education courses. An item is a list of alternatives.|
|gen_ed.slots|array of object|Yes|Audit-only requirements.|
|gen_ed.slots.code|string|Yes|Slot code, e.g. `FYS`.|
|gen_ed.slots.title|string|Yes|Name shown to the student.|
|gen_ed.slots.note|string|No|What satisfies it.|
|gen_ed.slots.waived_from_standing|string|No|`FRESHMAN`, `SOPHOMORE`, `JUNIOR` or `SENIOR`. From that standing on, the slot counts as done (waived), unless the audit gives its own verdict. Used for `FYS`.|
|versions|array of object|Yes|Editions of the major's rules.|
|versions.id|string|Yes|Stable identifier, e.g. `cs_bs_2023`. A version without id is rejected.|
|versions.label|string|Yes|Shown to the student.|
|versions.declared_from|term id or `""`|Yes|Applies when the major was declared in or after this term. `""` means no lower bound.|
|versions.declared_before|term id or `""`|Yes|Applies when the major was declared strictly before this term. `""` means no upper bound.|
|versions.core|array of item|Yes|Required CS courses. `["CS451", "CS651"]` is satisfied by either.|
|versions.capstone|course code|No|The capstone course. Marked in the requirement list.|
|versions.electives.count|integer|Yes|Number of CS electives.|
|versions.electives.from|array of course code|Yes|Courses that count as CS electives.|
|versions.electives.note|string|No|Exceptions, shown to the student.|
|versions.math_science|array of item|Yes|Required math and science courses.|
|versions.science_electives.count|integer|Yes|Number of science electives (1 before Spring 2023, 0 after).|
|versions.science_electives.note|string|No|Which courses count. There is no list, so the slot is audit-only (`SCIELEC`).|

## Student files
Both files live in `data/`, which is git-ignored: they hold personal data and are never committed.

### data/student.json
**Status:** Implemented. **Producer:** the `advisor` server, after a successful upload
(`POST /api/me/audit`). **Deleted** by `DELETE /api/me/audit`. The uploaded PDF is never stored.

#### Example

```JSON
{
  "info": { "name": "Baptiste, Nadia R", "schoolId": "09841176",
            "major": "COMPUTER SCIENCE, BACHELOR OF SCIENCE", "catalogYear": "2024FA",
            "entryTerm": "2024FA", "auditCredits": 103, "declaredTerm": "2024FA" },
  "programCode": "CMPSCI-BS",
  "records": [
    { "code": "CS110", "term": "2023FA", "grade": "T", "credits": 4, "status": "COMPLETED",   "source": "TRANSFER" },
    { "code": "CS451", "term": "2026FA", "grade": "",  "credits": 3, "status": "IN_PROGRESS", "source": "UMB" }
  ],
  "titles":       { "CS110": "JAVA PROGRAMMING", "CS451": "Compilers" },
  "reported":     { "earned": 103, "inProgress": 24, "gpa": 3.684 },
  "requirements": [ { "title": "WRITING PROFICIENCY COMPLETE", "status": "done" } ],
  "slotStatus":   { "WP": "done", "INTSEM": "done", "DV": "in_progress" },
  "warnings":     [ "the audit does not show when the major was declared; using catalog year Fall 2024 to choose the major version" ]
}
```

#### Definitions

|Key|Type|Required|Description|
| --- | --- | --- | --- |
|info.name|string|Yes|As printed on the audit: `Last, First Middle`.|
|info.schoolId|string|Yes|Student number printed on the audit.|
|info.major|string|Yes|Program title lines of the audit, joined with a comma.|
|info.catalogYear|term id|Yes|From `Catalog year: 2024FL`.|
|info.entryTerm|term id|Yes|First term with a UMB (non-transfer) course.|
|info.auditCredits|number|Yes|Credits earned according to the audit.|
|info.declaredTerm|term id|Yes|Selects the major version. Set to the catalog year, since the audit does not print a declaration term.|
|programCode|string|Yes|E.g. `CMPSCI-BS`.|
|records|array of object|Yes|One per course and term. A course printed in several audit sections is recorded once.|
|records.code|course code|Yes|From the course line, e.g. `CS 110` becomes `CS110`.|
|records.term|term id|Yes|Converted from the audit term.|
|records.grade|string|Yes|Letter grade, `P`, `T` (transfer), or `""` while in progress. Audit `IP` becomes in progress; `T` + letter (`TA-`) and `TR` become transfer.|
|records.credits|number|Yes|Credits of the attempt.|
|records.status|string|Yes|`COMPLETED` (needs a grade) or `IN_PROGRESS` (no grade).|
|records.source|string|Yes|`UMB`, `TRANSFER` or `AP`.|
|titles|object|Yes|Course code to title as printed on the audit. Used for courses the catalog does not know, such as transfer equivalents (`CS8101`).|
|reported|object|Yes|The audit's own totals, used to cross-check the parse. `-1` when not found.|
|requirements|array of object|Yes|Every requirement block with its verdict: `OK` becomes `done`, `+-` becomes `in_progress`, `NO` becomes `remaining`.|
|slotStatus|object|Yes|Verdicts for audit-only requirements, by slot code.|
|warnings|array of string|Yes|What the parser had to assume or skip.|

### data/plan.json
**Status:** Planned. **Producer:** the `advisor` server, through the plan endpoints. Only planned
courses are stored here; completed and in-progress courses come from `data/student.json`.

#### Example

```JSON
{ "nextId": 3,
  "entries": [ { "id": "e1", "courseCode": "CS436", "termId": "2027FA", "isPlaceholder": false },
               { "id": "e2", "courseCode": "CS4XX", "termId": "2027FA", "isPlaceholder": true } ] }
```

#### Definitions

|Key|Type|Required|Description|
| --- | --- | --- | --- |
|nextId|integer|Yes|Number used for the next entry id.|
|entries|array of object|Yes|Planned courses.|
|entries.id|string|Yes|`e` followed by a number. Stable: used by PATCH and DELETE.|
|entries.courseCode|course code or slot|Yes|A real course, or a placeholder slot.|
|entries.termId|term id|Yes|The planned term.|
|entries.isPlaceholder|boolean|Yes|True for a slot.|

## HTTP API
**Status:** Implemented, except the plan endpoints (Planned).

### API conventions
* Served by the `advisor` program on `http://127.0.0.1:8080`, reachable from the same machine only.
* All request and response bodies are JSON (`Content-Type: application/json`), except the audit
  upload, whose body is the PDF.
* Field names are `camelCase`. Course codes are canonical (see [Glossary](#glossary)).
* There is no login. `/api/me` is the single student whose audit was uploaded.
* During frontend development, Vite serves the page on port 5173 and forwards `/api/*` to 8080. In
  production `advisor` also serves the built frontend from `web/dist`.

### Errors

#### Example

```JSON
{ "error": "unknown course CS999" }
```

#### Definitions

|Status|When|
| --- | --- |
|400|Malformed parameter or body (bad `limit`, file that is not a PDF).|
|404|Unknown course or route, or no audit uploaded yet.|
|409|The request conflicts with the rules: unmet prerequisites, course already planned or completed. Planned: no endpoint returns it yet.|
|413|Upload larger than 5 MB.|
|422|The PDF cannot be read, or is not a UMB degree audit. The body adds `warnings`.|
|500|Server error, e.g. the student file cannot be saved. The message is for developers.|
|503|`pdftotext` is not installed on the server.|

Every non-2xx response has an `error` key with a readable message.

### Shared types
These types appear in several responses. The frontend mirrors them in `web/src/types.ts`.

#### Example

```TypeScript
type Status = "done" | "in_progress" | "planned" | "remaining";
type Group  = "cs" | "math_science" | "gen_ed" | "elective";

interface Course {
  code: string; title: string; credits: number | null;
  kind: "CS" | "GEN_ED" | "DISTRIBUTION"; area: string;
  prereqs: string[]; coreqs: string[]; note: string;
}
interface Term { id: string; label: string; year: number; academicYear: string; isCurrent: boolean }
interface PlanEntry {
  id: string; courseCode: string; termId: string;
  status: "done" | "in_progress" | "planned"; isPlaceholder: boolean; group: Group;
}
interface RequirementItem {
  code: string; title: string; credits: number | null; status: Status;
  isPlaceholder: boolean; auditOnly: boolean; note: string;
}
interface RequirementGroup { id: Group; name: string; done: number; total: number; items: RequirementItem[] }
```

#### Definitions

|Key|Type|Description|
| --- | --- | --- |
|Course.code|string|Canonical course code.|
|Course.title|string|`""` when unknown.|
|Course.credits|number or null|`null` when unknown (most scraped distribution courses).|
|Course.kind|string|Catalog category.|
|Course.area|string|Area code or `""`. A CS course may have one too: CS110 is `CS` with area `MT`.|
|Course.prereqs / coreqs / note|array / array / string|As in `course_details.json`.|
|Term.id / label|string|`2026FA` / `Fall 2026`.|
|Term.year|integer|Student's year, counted from the academic year of the first course (1, 2, ...).|
|Term.academicYear|string|`2026–27`.|
|Term.isCurrent|boolean|True for the term in session today.|
|PlanEntry.id|string|`r:CS110:2023FA` for a course from the audit; `e7` for a planned entry (Planned).|
|PlanEntry.group|string|Requirement group the course counted in, which decides its band in the plan tree.|
|RequirementItem.code|string|Course code, or slot code when `isPlaceholder` is true.|
|RequirementItem.auditOnly|boolean|Only the degree audit can confirm this item.|
|RequirementItem.note|string|`Any of: CS451, CS651`, `Capstone`, `Waived: past the first year`, or a rule note. `""` if none.|
|RequirementGroup.done / total|integer|Items with status `done`, and all items.|

### Endpoints

|Method|Path|Purpose|Status|
| --- | --- | --- | --- |
|GET|`/api/health`|Server and data status|Implemented|
|GET|`/api/courses`|Search the catalog|Implemented|
|GET|`/api/courses/:code`|One course|Implemented|
|POST|`/api/me/audit`|Upload a degree audit PDF|Implemented|
|GET|`/api/me`|What was read from the audit|Implemented|
|DELETE|`/api/me/audit`|Forget the student|Implemented|
|GET|`/api/me/dashboard`|Everything the Dashboard shows|Implemented|
|POST|`/api/plan/entries`|Plan a course|Planned|
|PATCH|`/api/plan/entries/:id`|Move a planned course|Planned|
|DELETE|`/api/plan/entries/:id`|Remove a planned course|Planned|

#### GET /api/health

```JSON
{ "status": "ok", "courses": 524, "dataErrors": [ "requirement \"Demonstrate writing proficiency ...\" names unknown course BC290" ] }
```

|Key|Type|Description|
| --- | --- | --- |
|status|string|Always `ok` when the server answers.|
|courses|integer|Courses in the catalog.|
|dataErrors|array of string|Every problem found while loading the catalog files.|

#### GET /api/courses

Request: `GET /api/courses?q=cs%2044&subject=CS&limit=20`

```JSON
{ "total": 5,
  "results": [ { "course": { "code": "CS442", "title": "Cybersecurity in the Internet of Things", "credits": 3,
                             "kind": "CS", "area": "", "prereqs": ["CS310"], "coreqs": [], "note": "" },
                 "satisfies": null } ] }
```

|Parameter|Required|Description|
| --- | --- | --- |
|q|No|Text to search. Matches, in this order of relevance: the exact code (`cs 310`), a code prefix (`cs 4`, `math`), then titles whose words **start** with every query word (`data struct` matches "Data Structures"; `cs` does not match "Physics"). Ties are ordered by code. Empty returns every course.|
|subject|No|Subject filter, any case (`CS`, `math`).|
|group|No|`cs`, `math_science`, `gen_ed` or `elective`. Until the Advisor is applied to search, the group comes from the course alone: CS category is `cs`, MATH and PHYSIC are `math_science`, others `gen_ed`; `elective` returns nothing.|
|limit|No|Results to return. Default 20, at most 100. A non-number or a value below 1 returns 400.|
|term, open|No|Accepted and ignored until offering and seat data exist.|

|Key|Type|Description|
| --- | --- | --- |
|total|integer|Matches before `limit`.|
|results.course|Course|The course.|
|results.satisfies|string or null|Requirement the course would fill for this student. Always `null` for now.|

#### GET /api/courses/:code
The code may be written any way `normalizeCode` accepts (`/api/courses/cs%20310`).
Returns `{ "course": Course, "satisfies": null }`, or 404 for an unknown course.

#### POST /api/me/audit
Body: the PDF itself, `Content-Type: application/pdf`, at most 5 MB. The server checks that it
starts with `%PDF-`, extracts the text with `pdftotext -layout`, parses it, saves the result to
`data/student.json`, and deletes its temporary copy of the PDF. Returns 200 with the same body as
`GET /api/me`. Errors: 400, 413, 422, 500, 503 (see [Errors](#errors)).

#### GET /api/me
Returns 404 until an audit is uploaded.

```JSON
{ "student": { "name": "Baptiste, Nadia R", "schoolId": "09841176", "major": "COMPUTER SCIENCE, BACHELOR OF SCIENCE",
               "programCode": "CMPSCI-BS", "catalogYear": "2024FA", "catalogYearLabel": "Fall 2024",
               "entryTerm": "2024FA", "standing": "Senior" },
  "totals":  { "creditsEarned": 103, "creditsInProgress": 24, "gpa": 3.6845,
               "reported": { "creditsEarned": 103, "creditsInProgress": 24, "gpa": 3.684 } },
  "records": [ { "code": "CS110", "term": "2023FA", "termLabel": "Fall 2023", "credits": 4, "grade": "T",
                 "status": "done", "source": "TRANSFER", "title": "JAVA PROGRAMMING" } ],
  "requirements": [ { "title": "WRITING PROFICIENCY COMPLETE", "status": "done" } ],
  "warnings": [ "the audit does not show when the major was declared; using catalog year Fall 2024 to choose the major version" ] }
```

|Key|Type|Description|
| --- | --- | --- |
|student|object|Identity and program as read from the audit. `standing` is computed from credits.|
|totals.creditsEarned / creditsInProgress / gpa|number|Computed by the backend from the records. `gpa` is `null` without graded UMB credit.|
|totals.reported|object|The audit's own numbers. A difference beyond rounding is added to `warnings` (the audit truncates its GPA: 3.6845 is printed 3.684).|
|records|array|Every course read, with `termLabel`, `status` (`done` or `in_progress`), `source` and `title`.|
|requirements|array|The audit's requirement blocks and verdicts.|
|warnings|array of string|Parser assumptions and cross-check differences.|

#### DELETE /api/me/audit
Returns 204 with no body. Forgets the student and deletes `data/student.json`.

#### GET /api/me/dashboard
Returns 404 until an audit is uploaded.

```JSON
{ "summary": {
    "student": { "name": "Nadia R Baptiste", "firstName": "Nadia", "initials": "NB",
                 "program": "Computer Science, B.S.", "standing": "Senior", "expectedGrad": "Spring 2027" },
    "creditsEarned": 103, "creditsInProgress": 24, "creditsRequired": 120,
    "gpa": 3.6845, "requirementsLeft": 11, "inProgressCount": 9 },
  "terms":   [ { "id": "2026FA", "label": "Fall 2026", "year": 5, "academicYear": "2026–27", "isCurrent": true } ],
  "plan":    [ { "id": "r:CS110:2023FA", "courseCode": "CS110", "termId": "2023FA",
                 "status": "done", "isPlaceholder": false, "group": "cs" } ],
  "courses": { "CS110": { "code": "CS110", "title": "Introduction to Computing", "credits": 4, "kind": "CS",
                          "area": "MT", "prereqs": [], "coreqs": [], "note": "..." } },
  "requirements": [ { "id": "cs", "name": "Major Core (CS)", "done": 10, "total": 13, "items": [] } ],
  "version":  { "id": "cs_bs_2023", "label": "Declared Spring 2023 or later" },
  "warnings": [ "assumed: a course may count for both the major and a distribution area" ] }
```

|Key|Type|Description|
| --- | --- | --- |
|summary.student|object|Display name (`First Middle Last`), first name, initials, program, standing, expected graduation.|
|summary.student.expectedGrad|string|Term label. The term of the last course, moved later by the fall and spring terms the remaining credits need at 15 credits per term.|
|summary.creditsEarned / creditsInProgress / creditsRequired|number|For the credits card.|
|summary.gpa|number or null|UMB GPA.|
|summary.requirementsLeft|integer|Requirement items not done (in progress and planned included).|
|summary.inProgressCount|integer|Requirement items in progress.|
|terms|array of Term|Every fall and spring from the first course's term to expected graduation (or today, if later), plus summer and winter terms that hold a course.|
|plan|array of PlanEntry|Courses from the audit, in their terms. Failed and withdrawn courses are left out. Planned entries are added with plan storage (Planned).|
|courses|object|Every real course referenced by `plan` or `requirements`, by code. Courses outside the catalog are described from the audit.|
|requirements|array of RequirementGroup|In order: `cs`, `math_science`, `gen_ed`, `elective`.|
|version|object|Major version applied.|
|warnings|array of string|Assumptions behind the numbers.|

#### POST /api/plan/entries (Planned)
Request `{ "courseCode": "CS436", "termId": "2027FA" }`. Returns 201 with the new PlanEntry.
Checks, in order: the course exists or is a placeholder (otherwise 404); it is not already
completed, in progress or planned (otherwise 409); every prerequisite is done, in progress or
planned in an **earlier** term and every co-requisite in the same term or earlier (otherwise
`409 { "error": "unmet prerequisites", "unmetPrereqs": ["CS430"] }`). Placeholders skip the
prerequisite check.

#### PATCH /api/plan/entries/:id (Planned)
Request `{ "termId": "2028SP" }`. Returns 200 with the updated PlanEntry. Same checks as POST for
the new term, plus 409 when a course planned later depends on this one staying earlier. Only
planned entries move; done and in-progress entries return 409.

#### DELETE /api/plan/entries/:id (Planned)
Returns 204. 404 for an unknown id; 409 for done and in-progress entries.

## Data quality rules
The producer enforces each rule at load or upload time. A failed rule becomes a message in
`dataErrors` (catalog) or `warnings` (audit) and the bad entry is skipped; loading continues.

|ID|Dimension|Applies to|Rule|Enforced by|
| --- | --- | --- | --- | --- |
|Q1|Validity|all course codes|Must normalize to a code with a subject and a number. Otherwise the entry is rejected.|`normalizeCode`, `Courses::add`|
|Q2|Uniqueness|catalog|One course per code. A course listed twice is merged.|`Courses::merge`|
|Q3|Consistency|catalog|Two sources may not disagree on a known value (area, title, credits, prerequisites). On conflict the first value is kept and the conflict reported.|`Courses::merge`|
|Q4|Referential integrity|`course_details.json`|Every prerequisite and co-requisite exists in the catalog.|`checkCourseReferences`|
|Q5|Validity|`course_details.json`|Prerequisites do not form a cycle.|`checkCourseReferences`|
|Q6|Referential integrity|`gen_ed_requirements.json`|Every course named by a requirement exists in the catalog. Known exception: BC290.|`checkLinks`|
|Q7|Referential integrity|`major_requirements.json`|Every course named by the rules exists; term ids and standings are valid.|`checkMajorReferences`|
|Q8|Validity|`course_details.json`|`category` is one of the three values; `credits` is a number of at least 0.|`loadCourseDetails`|
|Q9|Validity|audit upload|The file starts with `%PDF-` and is at most 5 MB.|`POST /api/me/audit`|
|Q10|Completeness|audit upload|A usable audit has a student name and at least one course line; otherwise 422.|`isUsableAudit`|
|Q11|Accuracy|audit upload|Credits earned, credits in progress and GPA computed from the parsed records match the audit's own totals (GPA within 0.001).|`crossCheck`|
|Q12|Uniqueness|student records|One record per course and term.|`parseAuditText`, `Student::addRecord`|
|Q13|Validity|student records|A completed record has a grade; an in-progress record has none.|`Student::addRecord`|

## Service levels

|Property|Commitment|
| --- | --- |
|Catalog freshness|As fresh as the last scraper run and the last hand edit. Read once at server start; restart the server after a change.|
|Student data freshness|As of the uploaded audit. Replaced on the next upload.|
|Retention: uploaded PDF|Not retained. Deleted right after text extraction.|
|Retention: `data/student.json`|Until the student removes it (`DELETE /api/me/audit`) or uploads a new audit.|
|Availability|Local development only: the server listens on `127.0.0.1` and has no uptime commitment.|
|Upload limit|5 MB per PDF.|
|Dependencies|`pdftotext` (Poppler) on the server machine for uploads; without it uploads return 503 and everything else works.|

## Security and privacy
* A degree audit contains a student number and grades. Only parsed data is kept, in `data/`, which
  is git-ignored. The PDF is written to a private temporary file (mode 0600) for extraction and
  deleted immediately.
* The Degree Audit page shows only the last four digits of the student number.
* `pdftotext` is started directly, without a shell, so a file name cannot be read as a command.
* The server has no authentication. It must not be exposed beyond `127.0.0.1`.
* Test data is synthetic: `test/fixtures/pseudo-audit_1.pdf` is marked "SYNTHETIC TEST DATA" on
  every page. Real audits are never committed.

## Known gaps

|Gap|Effect|
| --- | --- |
|BC290 is not in the catalog.|Reported by Q6 on every start.|
|Many distribution courses lack credits.|`Course.credits` is `null`; credit estimates assume 3.|
|Areas of courses outside the scraped lists are unknown (e.g. ENGL262, MUSIC106).|Their distribution slots show as remaining even when the audit counts them.|
|The audit does not print the declaration term.|The catalog year selects the major version.|
|Upper-level residency and major GPA rules are not enforced.|Loaded from `major_requirements.json` only.|
|Distribution rule notes are not enforced (e.g. "Calculus II or higher").|Shown to the student as text.|
|A course may count for both the major and a distribution area.|Assumption, listed in dashboard `warnings`.|
|GPA counts every attempt of a repeated course.|UMB's repeat policy is not modelled.|
|No offering or seat data.|`term` and `open` search parameters are ignored.|

## Change management
1. A change to a key, a type, a rule or an endpoint updates this document and the code on both
   sides in the same branch.
2. Version numbers follow semantic versioning: a new optional key or endpoint increases the minor
   version; removing or changing the meaning of a key increases the major version.
3. A new key is optional for consumers until both sides implement it.
4. An existing key is never given a new meaning. Add a new key and mark the old one deprecated.
5. Moving an item from Planned to Implemented updates its status here when the code is merged.
