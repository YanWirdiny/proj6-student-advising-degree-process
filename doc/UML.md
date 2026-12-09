# UML: UMB Degree Advising

## Executive summary
This document describes the structure and behavior of the UMB Degree Advising project with UML
diagrams: which parts the system is built from, the classes in each part, and how they work
together in the main flows. It covers the C++ backend (catalog, student, Advisor), the HTTP server,
the scraper, and the TypeScript frontend.

The diagrams are written in [Mermaid](https://mermaid.js.org/), a text format that GitHub and the
VS Code Markdown preview draw as images. Each diagram lives next to its explanation, and changes to
it show up as normal text in a diff. The data each part exchanges is defined in
[data-contract.md](data-contract.md).

## Table of contents
* [Notation](#notation)
* [Component diagram](#component-diagram)
* [Class diagrams](#class-diagrams)
  * [Catalog](#catalog)
  * [Student and audit](#student-and-audit)
  * [Advisor](#advisor)
  * [Server](#server)
  * [Scraper](#scraper)
  * [Frontend modules](#frontend-modules)
* [Sequence diagrams](#sequence-diagrams)
  * [Server startup](#server-startup)
  * [Uploading a degree audit](#uploading-a-degree-audit)
  * [Loading the dashboard](#loading-the-dashboard)
* [Design notes](#design-notes)
* [Keeping the diagrams current](#keeping-the-diagrams-current)

## Notation

|Symbol|Meaning|
| --- | --- |
|`+` / `-`|Public / private member.|
|Underlined operation|Static. Used for C++ free functions, which have no object.|
|`«utility»`|A source file of free functions (for example `catalog_loader.cpp`), drawn as a class with only static operations.|
|`«enumeration»`|A C++ `enum class`.|
|`«struct»`|Plain data: every member public, no rules to protect.|
|Filled diamond `*--`|Composition: the whole owns the part, which does not exist without it.|
|Hollow diamond `o--`|Aggregation: the whole refers to parts that exist on their own.|
|Solid arrow `-->`|Association: a long-lived reference.|
|Dashed arrow `..>`|Dependency: uses the other element (parameter, return value, call).|

Parameter lists are shortened to the names that matter. The headers in `src/` are the reference
for exact signatures.

## Component diagram
The build produces three programs from four libraries. Arrows point from the user to the used.

```mermaid
flowchart LR
  subgraph external["External"]
    umb["UMB web pages"]
    pdf["Degree audit PDF<br/>(from WISER)"]
    poppler["pdftotext<br/>(Poppler)"]
    browser["Web browser"]
  end

  subgraph data["Data files"]
    catalog[("catalog/*.json")]
    student[("data/student.json")]
    plan[("data/plan.json")]
  end

  subgraph scraperExe["scraper (program)"]
    scraperLib["scraper_lib<br/>src/scraper"]
  end

  subgraph advisorExe["advisor (program)"]
    serverLib["server_lib<br/>src/server"]
    subgraph backend["backend library"]
      catalogPkg["src/catalog"]
      studentPkg["src/student"]
      advisorPkg["src/advisor"]
    end
  end

  web["web frontend<br/>web/src (Vite + TypeScript)"]

  umb -->|HTTP via libcurl| scraperLib
  scraperLib -->|writes| catalog
  catalogPkg -->|reads at startup| catalog
  serverLib --> catalogPkg
  serverLib --> studentPkg
  serverLib --> advisorPkg
  advisorPkg --> catalogPkg
  advisorPkg --> studentPkg
  studentPkg --> catalogPkg
  serverLib -->|runs| poppler
  serverLib -->|reads / writes| student
  serverLib -->|reads / writes| plan
  pdf -->|upload| web
  browser --> web
  web -->|"HTTP /api (JSON)"| serverLib
```

|Component|Folder|Responsibility|Depends on|
| --- | --- | --- | --- |
|catalog|`src/catalog`|Courses, course codes, terms, major rules; loading and checking the catalog files.|nlohmann/json|
|student|`src/student`|A student's course records, GPA and standing; parsing degree-audit text.|catalog|
|advisor|`src/advisor`|Status of every degree requirement for one student.|catalog, student|
|server_lib|`src/server`|HTTP routes, JSON responses, PDF text extraction, student and plan storage, plan checks.|backend, cpp-httplib|
|scraper_lib|`src/scraper`|Fetches UMB pages and writes the scraped catalog files.|catalog types, libcurl|
|web|`web/src`|Pages, search, plan tree; adding, moving and removing planned courses.|HTTP API only|

The backend never includes server or scraper code, and the frontend knows the backend only through
the HTTP API.

## Class diagrams

### Catalog
Everything about courses and degree rules, independent of any student.

```mermaid
classDiagram
  direction LR

  class CourseCategory {
    <<enumeration>>
    CS
    GEN_ED
    DISTRIBUTION
  }

  class Course {
    <<struct>>
    +string code
    +CourseCategory category
    +string distArea
    +string name
    +double credits
    +vector~string~ prereqs
    +vector~string~ coreqs
    +string note
  }

  class Courses {
    -map~string,Course~ byCode_
    +add(Course course) bool
    +merge(Course course) bool
    +find(string code) Course
    +contains(string code) bool
    +size() size_t
    +all() map~string,Course~
    +search(string query) vector~Course~
    +inCategory(CourseCategory c) vector~Course~
    +inArea(string area) vector~Course~
  }

  class GenEdRequirement {
    <<struct>>
    +string phase
    +string text
    +vector~string~ courses
    +vector~string~ areas
  }

  class DistributionRule {
    <<struct>>
    +string program
    +vector~string~ areas
    +int minCourses
    +vector~pair~ minPerArea
    +string note
  }

  class MajorRules {
    <<struct>>
    +string program
    +double creditsRequired
    +int minUpperLevelAtUmb
    +double minMajorGpa
    +string distributionProgram
    +vector~vector~string~~ genEdCourses
    +vector~RequirementSlot~ genEdSlots
    +vector~MajorVersion~ versions
  }

  class MajorVersion {
    <<struct>>
    +string id
    +string label
    +string declaredFrom
    +string declaredBefore
    +vector~vector~string~~ core
    +string capstone
    +ElectiveRule electives
    +vector~vector~string~~ mathScience
    +ElectiveRule scienceElectives
  }

  class ElectiveRule {
    <<struct>>
    +int count
    +vector~string~ from
    +string note
  }

  class RequirementSlot {
    <<struct>>
    +string code
    +string title
    +string note
    +string waivedFromStanding
  }

  class CourseCode {
    <<utility>>
    +normalizeCode(string raw)$ string
    +subjectOf(string code)$ string
  }

  class Terms {
    <<utility>>
    +termOrder(string termId)$ int
    +termLabel(string termId)$ string
    +termFromAudit(string auditTerm)$ string
    +termForDate(int year, int month)$ string
    +nextRegularTerm(string termId)$ string
    +academicYearOf(string termId)$ int
  }

  class Major {
    <<utility>>
    +versionFor(MajorRules rules, string declaredTerm)$ MajorVersion
    +satisfiesItem(vector~string~ alternatives, string code)$ bool
  }

  class CatalogLoader {
    <<utility>>
    +loadCourses(csPath, genEdPath, Courses out, errors)$ bool
    +loadCourseDetails(path, Courses out, errors)$ bool
    +checkCourseReferences(Courses catalog, errors)$ bool
    +loadGenEd(path, errors)$ vector~GenEdRequirement~
    +loadDistributionRules(path, errors)$ vector~DistributionRule~
    +checkLinks(Courses catalog, genEd, errors)$ bool
    +loadMajorRules(path, MajorRules out, errors)$ bool
    +checkMajorReferences(Courses catalog, MajorRules rules, errors)$ bool
  }

  Courses "1" *-- "0..*" Course : byCode_
  Course --> CourseCategory
  MajorRules "1" *-- "1..*" MajorVersion
  MajorRules "1" *-- "0..*" RequirementSlot
  MajorVersion "1" *-- "2" ElectiveRule
  Courses ..> CourseCode : normalizes codes
  Major ..> Terms : compares terms
  Major ..> MajorRules
  CatalogLoader ..> Courses : fills
  CatalogLoader ..> MajorRules : fills
  CatalogLoader ..> GenEdRequirement : creates
  CatalogLoader ..> DistributionRule : creates
```

* **Course** is a struct: one course has no rule of its own to protect.
* **Courses** is the class that has rules: every code is normalized and stored once. `merge`
  combines a course found in two files, filling empty fields and refusing real conflicts.
* An **item** in `core`, `mathScience` and `genEdCourses` is a list of alternatives:
  `{"CS451", "CS651"}` is satisfied by either course.
* `find` returns a pointer to the stored course, or `nullptr` when the code is unknown.
  `versionFor` likewise returns a pointer or `nullptr`.

### Student and audit
A student's history, and how it is read from a degree audit.

```mermaid
classDiagram
  direction LR

  class CourseStatus {
    <<enumeration>>
    COMPLETED
    IN_PROGRESS
  }
  class CourseSource {
    <<enumeration>>
    UMB
    TRANSFER
    AP
  }
  class ClassStanding {
    <<enumeration>>
    FRESHMAN
    SOPHOMORE
    JUNIOR
    SENIOR
  }

  class CourseRecord {
    <<struct>>
    +string code
    +string term
    +string grade
    +double credits
    +CourseStatus status
    +CourseSource source
  }

  class StudentInfo {
    <<struct>>
    +string name
    +string schoolId
    +string major
    +string catalogYear
    +string entryTerm
    +double auditCredits
    +string declaredTerm
  }

  class Student {
    -StudentInfo info_
    -vector~CourseRecord~ records_
    +Student(StudentInfo info)
    +info() StudentInfo
    +records() vector~CourseRecord~
    +addRecord(CourseRecord record) bool
    +hasPassed(string code, string minGrade) bool
    +isTaking(string code) bool
    +isTransfer() bool
    +creditsCompleted() double
    +creditsInProgress() double
    +standing() ClassStanding
    +gpa() double
    +gpaForCourses(codes) double
  }

  class Grades {
    <<utility>>
    +earnsCredit(string grade)$ bool
    +meetsMinimum(string grade, string minGrade)$ bool
  }

  class AuditRequirement {
    <<struct>>
    +string title
    +ReqStatus status
  }

  class AuditData {
    <<struct>>
    +StudentInfo info
    +string programCode
    +vector~CourseRecord~ records
    +map~string,string~ titles
    +double reportedEarned
    +double reportedInProgress
    +double reportedGpa
    +vector~AuditRequirement~ requirements
    +map~string,ReqStatus~ slotStatus
    +vector~string~ warnings
  }

  class AuditParser {
    <<utility>>
    +parseAuditText(string text)$ AuditData
    +isUsableAudit(AuditData audit)$ bool
    +buildStudent(AuditData audit, warnings)$ Student
    +crossCheck(Student student, AuditData audit)$ vector~string~
  }

  Student "1" *-- "1" StudentInfo
  Student "1" *-- "0..*" CourseRecord
  CourseRecord --> CourseStatus
  CourseRecord --> CourseSource
  Student ..> ClassStanding : standing()
  Student ..> Grades : credits and GPA
  AuditData "1" *-- "1" StudentInfo
  AuditData "1" *-- "0..*" CourseRecord
  AuditData "1" *-- "0..*" AuditRequirement
  AuditParser ..> AuditData : creates
  AuditParser ..> Student : builds
```

* **Student** is a class: `addRecord` rejects malformed codes, a completed record without a grade,
  an in-progress record with one, and a duplicate course in the same term. Credits, standing and GPA
  are always computed from the records, never stored.
* **AuditData** is everything read from one audit, before it becomes a `Student`. It keeps the
  audit's own totals (`reported*`) so `crossCheck` can compare them with what `Student` computes.
* `ReqStatus` is defined with the Advisor (next diagram).

### Advisor
Compares one student with the degree rules.

```mermaid
classDiagram
  direction LR

  class ReqStatus {
    <<enumeration>>
    DONE
    IN_PROGRESS
    PLANNED
    REMAINING
  }

  class PlannedCourse {
    <<struct>>
    +string code
    +string term
    +double credits
  }

  class RequirementItemStatus {
    <<struct>>
    +string code
    +string title
    +double credits
    +ReqStatus status
    +bool isPlaceholder
    +bool auditOnly
    +string note
  }

  class RequirementGroupStatus {
    <<struct>>
    +string id
    +string name
    +vector~RequirementItemStatus~ items
    +done() int
    +total() int
  }

  class AuditSummary {
    <<struct>>
    +double creditsEarned
    +double creditsInProgress
    +double creditsPlanned
    +double creditsRequired
    +double gpa
    +int requirementsLeft
    +int inProgressCount
  }

  class AuditReport {
    <<struct>>
    +string versionId
    +string versionLabel
    +vector~RequirementGroupStatus~ groups
    +AuditSummary summary
    +vector~string~ warnings
  }

  class Advisor {
    <<utility>>
    +auditStudent(Student, Courses, MajorRules, distributionRules, planned, slotStatus)$ AuditReport
  }

  AuditReport "1" *-- "4" RequirementGroupStatus
  AuditReport "1" *-- "1" AuditSummary
  RequirementGroupStatus "1" *-- "0..*" RequirementItemStatus
  RequirementItemStatus --> ReqStatus
  Advisor ..> AuditReport : creates
  Advisor ..> PlannedCourse : reads
  Advisor ..> Student : reads
  Advisor ..> Courses : reads
  Advisor ..> MajorRules : reads
```

`auditStudent` works in a fixed order so a course is never counted twice inside the major:
core courses, then math and science, then CS electives from what is left. General education
courses come next. Distribution areas are filled per area first, then from the pool; a course may
also count there when the major already used it (an assumption reported in `warnings`). Courses
used nowhere become free electives, and `FREE` slots cover the credits still missing to reach
`creditsRequired`. Audit-only slots take their status from `slotStatus`, or are waived by standing.
The four groups are always `cs`, `math_science`, `gen_ed`, `elective`, in that order.

### Server
The `advisor` program: HTTP routes over the backend.

```mermaid
classDiagram
  direction LR

  class AppData {
    <<struct>>
    +Courses catalog
    +vector~GenEdRequirement~ genEd
    +vector~DistributionRule~ distributionRules
    +MajorRules majorRules
    +vector~string~ dataErrors
  }

  class StudentStore {
    -string path_
    -mutex mutex_
    -optional~AuditData~ audit_
    +StudentStore(string path)
    +load(errors) bool
    +set(AuditData audit, string error) bool
    +clear(string error) bool
    +get() optional~AuditData~
  }

  class PlanEntry {
    <<struct>>
    +string id
    +string courseCode
    +string termId
    +bool isPlaceholder
  }

  class PlanStore {
    -string path_
    -mutex mutex_
    -int nextId_
    -vector~PlanEntry~ entries_
    +PlanStore(string path)
    +load(errors) bool
    +entries() vector~PlanEntry~
    +find(string id) optional~PlanEntry~
    +add(string courseCode, string termId, PlanEntry added, string error) bool
    +setTerm(string id, string termId, PlanEntry moved, string error) bool
    +remove(string id, string error) bool
    +clear(string error) bool
    +dropTaken(AuditData audit, dropped, string error) bool
    +importRegistered(AuditData audit, string currentTerm, added, string error) bool
  }

  class Placement {
    <<struct>>
    +PlacementProblem problem
    +string message
    +vector~string~ courses
    +ok() bool
  }

  class PlacementProblem {
    <<enumeration>>
    NONE
    INVALID_TERM
    UNKNOWN_COURSE
    PAST_TERM
    ALREADY_TAKEN
    ALREADY_PLANNED
    UNMET_PREREQS
    BREAKS_LATER
  }

  class PlanRules {
    <<utility>>
    +checkPlacement(Courses catalog, AuditData audit, plan, string courseCode, string termId, string currentTerm, string movingId)$ Placement
    +unmetPrereqs(Courses catalog, AuditData audit, plan, PlanEntry entry)$ vector~string~
    +auditThrough(AuditData audit, string currentTerm)$ AuditData
    +takenRecord(string code, AuditData audit)$ CourseRecord
    +planToJson(int nextId, entries)$ json
    +planEntriesFromJson(json j, int nextId)$ vector~PlanEntry~
  }

  class SearchParams {
    <<struct>>
    +string q
    +string group
    +string subject
    +int limit
  }

  class DisplayName {
    <<struct>>
    +string first
    +string full
    +string initials
  }

  class App {
    <<utility>>
    +loadAppData(string dataDir)$ AppData
    +registerRoutes(Server server, AppData app)$
    +registerStudentRoutes(Server server, AppData app, StudentStore store, PlanStore plan)$
    +currentTerm()$ string
    +healthJson(AppData app)$ json
    +courseJson(Course course)$ json
    +catalogGroup(Course course)$ string
    +parseSearchParams(Request req, SearchParams out)$ string
    +searchJson(AppData app, SearchParams params)$ json
    +meJson(AuditData audit)$ json
    +errorJson(string message)$ json
  }

  class Dashboard {
    <<utility>>
    +dashboardJson(AppData app, AuditData audit, string currentTerm, planEntries)$ json
    +displayName(string auditName)$ DisplayName
    +expectedGraduation(AuditData audit, double creditsStillNeeded)$ string
  }

  class PdfText {
    <<utility>>
    +pdfToText(string pdfBytes, string text, string error)$ bool
    +looksLikePdf(string bytes)$ bool
  }

  class StudentStoreJson {
    <<utility>>
    +auditToJson(AuditData audit)$ json
    +auditFromJson(json j)$ AuditData
    +statusName(ReqStatus status)$ string
    +statusFromName(string name)$ ReqStatus
  }

  AppData "1" *-- "1" Courses
  AppData "1" *-- "1" MajorRules
  StudentStore "1" o-- "0..1" AuditData : current student
  App ..> AppData : loads, reads
  App ..> StudentStore : routes /api/me
  App ..> SearchParams
  App ..> PdfText : upload
  App ..> AuditParser : upload
  App ..> Dashboard : /api/me/dashboard
  Dashboard ..> Advisor : auditStudent
  Dashboard ..> DisplayName
  StudentStore ..> StudentStoreJson : file format
  PlanStore "1" *-- "*" PlanEntry : planned courses
  App ..> PlanStore : routes /api/plan/entries
  App ..> PlanRules : checks before saving
  PlanRules ..> Placement
  Placement --> PlacementProblem
  PlanStore ..> PlanRules : file format, takenRecord
  Dashboard ..> PlanRules : auditThrough, unmetPrereqs
```

* **AppData** is loaded once at startup and only read afterwards, so routes share it without a lock.
* **StudentStore** changes while the server runs (uploads, removals). HTTP requests run on several
  threads, so every access goes through `mutex_`. Saving writes a temporary file and renames it, so
  a crash never leaves half a file.
* **Files.** `app.cpp` loads the data and builds the JSON bodies; the routes are in
  `routes_catalog.cpp`, `routes_student.cpp` and `routes_plan.cpp`, which share `routes.h`
  (`sendJson`, `sendNoAudit`, reading a JSON body). The plan's rules (`PlanRules` above) are
  `plan_rules.h`; its storage (`PlanStore`) is `plan_store.h`.
* **PlanStore** holds the planned courses (`data/plan.json`) with the same locking and saving as
  `StudentStore`. It does not check placements: a route calls `checkPlacement` first, then saves.
  The check and the save are two steps, acceptable for one local user.
* **The planner view of the audit** (`auditThrough`) leaves out registrations for a later term:
  those are plan entries (copied on upload by `importRegistered`). The dashboard and every plan
  check use it, so no course is counted twice.
* Response bodies are built by plain functions (`healthJson`, `searchJson`, `meJson`,
  `dashboardJson`), which tests call without starting a server.

### Scraper
The `scraper` program: fetches UMB pages and writes the two scraped catalog files.

```mermaid
classDiagram
  direction LR

  class SeedCategory {
    <<enumeration>>
    CS_COURSE
    CATALOG
    GEN_ED
    DISTRIBUTION
    DISTRIBUTION_COURSES
  }

  class Seed {
    <<struct>>
    +string url
    +SeedCategory category
    +string area
  }

  class Politeness {
    -int delay_
    +Politeness(int delay)
    +wait() void
  }

  class Fetcher {
    -Politeness politeness_
    +Fetcher(int delayMs)
    +fetch(string url) string
  }

  class HtmlBlock {
    <<struct>>
    +string tag
    +string text
  }

  class HtmlParser {
    +extractText(string html) string
    +extractBlocks(string html) vector~HtmlBlock~
  }

  class CourseExtractor {
    +extract(string text) vector~Course~
  }

  class GenEdExtractor {
    +extract(vector~HtmlBlock~ blocks) vector~GenEdRequirement~
  }

  class DistributionExtractor {
    +extract(vector~HtmlBlock~ blocks) vector~DistributionArea~
  }

  class DistributionCourseExtractor {
    +extract(vector~HtmlBlock~ blocks, string area) vector~DistributionCourse~
  }

  class CourseStorage {
    -string filepath_
    -set~string~ seen_
    -vector~Course~ courses_
    +CourseStorage(string filepath)
    +add(vector~Course~ courses) void
    +save() void
  }

  class RequirementStorage {
    -string filepath_
    -vector~GenEdRequirement~ genEd_
    -vector~DistributionArea~ areas_
    -set~string~ seenCourses_
    -vector~DistributionCourse~ distCourses_
    +RequirementStorage(string filepath)
    +addGenEd(vector~GenEdRequirement~ reqs) void
    +addAreas(vector~DistributionArea~ areas) void
    +addDistributionCourses(vector~DistributionCourse~ courses) void
    +save() void
  }

  class Seeds {
    <<utility>>
    +getSeeds()$ vector~Seed~
  }

  class Requirements {
    <<utility>>
    +getDistributionRules()$ vector~DistributionRule~
  }

  Seed --> SeedCategory
  Fetcher "1" *-- "1" Politeness
  HtmlParser ..> HtmlBlock : creates
  GenEdExtractor ..> HtmlBlock : reads
  DistributionExtractor ..> HtmlBlock : reads
  DistributionCourseExtractor ..> HtmlBlock : reads
  CourseStorage "1" *-- "0..*" Course : courses_
  Seeds ..> Seed : creates
```

`main` reads the seeds, fetches each page through `Fetcher` (which waits between requests through
`Politeness`), turns HTML into text or blocks with `HtmlParser`, extracts courses and requirements,
and saves them with `CourseStorage` (`catalog/cs_courses.json`) and `RequirementStorage`
(`catalog/gen_ed_requirements.json`). `Course`, `GenEdRequirement`, `DistributionArea`,
`DistributionCourse` and `DistributionRule` are the shared types in `src/catalog/types.h`.

### Frontend modules
The frontend has no classes of its own beyond one error type; it is organized in modules. Arrows
point from the importing module to the imported one. `dom.ts` (`el`, `svg`) and `format.ts`
(`displayCode`) are used by almost every module and left out of the arrows.

```mermaid
flowchart TB
  main["main.ts<br/>page shell, hash routing"]
  dash["dashboard-page.ts<br/>puts the cards together;<br/>runs remove and move"]
  header["dashboard-header.ts<br/>welcome, stat cards"]
  card["plan-card.ts<br/>tree card: question, result, tree"]
  reqs["requirements-card.ts<br/>requirements, status tabs"]
  audit["audit-page.ts<br/>drop zone, parsed results"]
  search["search.ts<br/>navbar box, dropdown, filters"]
  row["search-row.ts<br/>one result: state, + Add, term picker"]
  tree["plan-tree.ts<br/>draws the tree as SVG"]
  interact["tree-interactions.ts<br/>drag, ← →, ✕"]
  layout["layout-tree.ts<br/>layoutTree, columnAt<br/>(pure, unit-tested)"]
  state["plan-state.ts<br/>shared copy of the dashboard data;<br/>add, move, remove, refresh"]
  model["plan-model.ts<br/>terms, course state, wording<br/>(pure, unit-tested)"]
  filter["requirement-filter.ts<br/>which items a tab shows<br/>(pure, unit-tested)"]
  api["api.ts<br/>fetch wrapper, ApiRequestError"]
  types["types.ts<br/>contract types"]
  server[("advisor HTTP API")]

  main --> dash
  main --> audit
  main --> search
  dash --> header
  dash --> card
  dash --> reqs
  dash --> state
  card --> tree
  reqs --> filter
  tree --> layout
  tree --> interact
  interact --> layout
  search --> row
  search --> state
  row --> state
  audit --> state
  state --> api
  dash --> model
  row --> model
  tree --> model
  interact --> model
  state --> model
  search --> api
  audit --> api
  api -->|/api/*| server
  layout --> types
  model --> types
  api --> types
```

|Module|Main export|Role|
| --- | --- | --- |
|`main.ts`|(entry point)|Builds the navbar and switches pages on the URL hash (`#/`, `#/audit`).|
|`dashboard-page.ts`|`renderDashboardPage`|The Dashboard: loads from `plan-state`, redraws on every plan change while on screen, and runs removing (asks first when another planned course needs the course) and moving. Keeps the tree scroll and the requirements tab across redraws.|
|`dashboard-header.ts`|`dashboardHeader`|Welcome line and the three stat cards.|
|`plan-card.ts`|`planCard`, `PlanCardUi`|The plan card: the confirmation before a removal, the result line (shown on failure, read aloud on success), the empty-plan message, and the tree.|
|`requirements-card.ts`|`requirementsCard`, `RequirementsView`|Full Degree Requirements: one column per group, status tabs, one row per item.|
|`audit-page.ts`|`renderAuditPage`|Upload, results table, replace and remove. Refreshes `plan-state` after an upload or a removal.|
|`search.ts`|`mountSearch`|Search box, results dropdown, filter pills, keyboard shortcuts. Rows come from `search-row.ts` and update on every plan change.|
|`search-row.ts`|`resultRow`|One result: Completed, In progress, `✓ Planned · term`, or `+ Add` with a term picker and the server's answer.|
|`plan-tree.ts`|`drawPlanTree`, `TreeOptions`|Paints the layout as SVG: bands, drop zones, header, edges, courses; a planned course that lost a prerequisite gets the warning.|
|`tree-interactions.ts`|`addDrag`, `addArrowKeys`, `addRemove`|What a planned course reacts to: pointer dragging between terms, ← →, the ✕ and Delete. Calls back the page (`onMove`, `onRemove`); never the server.|
|`layout-tree.ts`|`layoutTree`, `columnAt`, `bandOf`, `edgePath`|Computes coordinates, and the term column under a point. No DOM, so `node --test` runs its tests.|
|`plan-state.ts`|`planState`, `createPlanState`|One shared copy of the dashboard data. Loads once, refetches after `addCourse`, `moveEntry` and `removeEntry`, and notifies listeners. Newer answers win over late older ones. Built by a factory so tests pass a fake server.|
|`plan-model.ts`|`termLabel`, `plannableTerms`, `adjacentTerm`, `courseState`, `dependentsOf`, `refusalMessage`, `unmetText`|Pure planner logic: which terms can be planned, where a course stands, who needs a course, and the server's refusals in words. Unit-tested.|
|`requirement-filter.ts`|`matchesRequirementTab`|Which requirement items a status tab shows. Unit-tested.|
|`api.ts`|`api`, `ApiRequestError`|One function per endpoint, plan entries included; non-2xx responses become `ApiRequestError` carrying the error body.|
|`dom.ts`, `format.ts`, `types.ts`|`el`, `svg`; `displayCode`; contract types|Shared helpers and the mirror of the data contract's types.|

## Sequence diagrams

### Server startup
Loading the catalog. Every problem is collected in `dataErrors`; loading never stops on one.

```mermaid
sequenceDiagram
  participant Main as main()
  participant App as App
  participant Loader as CatalogLoader
  participant Cat as Courses
  participant Store as StudentStore
  participant Http as httplib::Server

  Main->>App: loadAppData("catalog")
  App->>Loader: loadCourses(cs_courses, gen_ed_requirements)
  Loader->>Cat: merge(course) for each entry
  App->>Loader: loadCourseDetails(course_details)
  Loader->>Cat: merge(course) adds titles, credits, prereqs
  App->>Loader: checkCourseReferences(), loadGenEd(), loadDistributionRules(), checkLinks()
  App->>Loader: loadMajorRules(major_requirements), checkMajorReferences()
  App-->>Main: AppData (catalog, rules, dataErrors)
  Main->>Store: load() reads data/student.json if present
  Main->>Main: PlanStore.load() reads data/plan.json if present
  Main->>Http: registerRoutes(), registerStudentRoutes(), mount web/dist
  Main->>Http: listen("127.0.0.1", 8080)
```

### Uploading a degree audit
The PDF never leaves the server's memory except as a private temporary file, deleted at once.

```mermaid
sequenceDiagram
  actor Student
  participant Page as audit-page.ts
  participant Route as POST /api/me/audit
  participant Pdf as PdfText
  participant Tool as pdftotext
  participant Parser as AuditParser
  participant Store as StudentStore

  Student->>Page: drop PDF on the drop zone
  Page->>Page: check type and size (5 MB)
  Page->>Route: POST body = PDF
  Route->>Pdf: looksLikePdf(bytes)
  alt not a PDF
    Route-->>Page: 400 "the file is not a PDF"
  end
  Route->>Pdf: pdfToText(bytes)
  Pdf->>Tool: run -layout on a temporary file
  Tool-->>Pdf: text
  Pdf->>Pdf: delete the temporary file
  Pdf-->>Route: text
  Route->>Parser: parseAuditText(text)
  Parser-->>Route: AuditData
  alt no name or no course lines
    Route-->>Page: 422 "not a UMass Boston degree audit"
  end
  Route->>Store: set(audit) writes data/student.json
  Route->>Parser: buildStudent(), crossCheck()
  Route->>Route: PlanStore.dropTaken(auditThrough(audit, now))
  Route->>Route: PlanStore.importRegistered(audit, now)
  Route-->>Page: 200 student, totals, records, warnings (plan changes listed)
  Page->>Page: planState.refresh()
  Page-->>Student: parsed results to check
```

### Loading the dashboard

```mermaid
sequenceDiagram
  actor Student
  participant Page as dashboard-page.ts
  participant Route as GET /api/me/dashboard
  participant Store as StudentStore
  participant Dash as Dashboard
  participant Parser as AuditParser
  participant Adv as Advisor
  participant Layout as layoutTree
  participant Tree as plan-tree.ts

  Student->>Page: open #/
  Page->>Page: planState.load() (cached after the first answer)
  Page->>Route: GET
  Route->>Store: get()
  alt no audit uploaded
    Route-->>Page: 404
    Page-->>Student: "Upload your degree audit" card
  end
  Route->>Dash: dashboardJson(app, audit, current term, plan entries)
  Dash->>Dash: auditThrough(audit, current term)
  Dash->>Parser: buildStudent(planner view)
  Dash->>Adv: auditStudent(student, catalog, rules, distribution, planned, slotStatus)
  Adv-->>Dash: AuditReport
  Dash->>Dash: summary, terms, plan, courses, requirements
  Dash-->>Route: json
  Route-->>Page: 200
  Page->>Tree: drawPlanTree(dashboard, width)
  Tree->>Layout: layoutTree(terms, plan, courses)
  Layout-->>Tree: nodes, edges, bands
  Tree-->>Page: SVG
  Page-->>Student: header, plan tree, requirements
```

### Changing the plan
Adding from search, moving (drag or ← →) and removing follow the same path: the page asks the
server, which checks and saves; then one refresh updates every part of the page.

```mermaid
sequenceDiagram
  actor Student
  participant UI as search-row.ts / tree-interactions.ts
  participant Page as dashboard-page.ts
  participant State as plan-state.ts
  participant Route as /api/plan/entries
  participant Rules as checkPlacement
  participant Plan as PlanStore

  Student->>UI: + Add and a term / drop on a term / ✕
  UI->>Page: onMove(entry, term) or onRemove(entry)
  opt removing a course another planned course needs
    Page-->>Student: "CS 310 needs CS 210. Remove anyway?"
    Student->>Page: Remove
  end
  Page->>State: addCourse / moveEntry / removeEntry
  State->>Route: POST / PATCH / DELETE
  Route->>Rules: checkPlacement(catalog, planner view, plan, course, term, now)
  alt refused
    Rules-->>Route: problem, message, courses
    Route-->>State: 400 / 404 / 409 with unmetPrereqs or dependentCourses
    State-->>Page: refusalMessage(...) in words
    Page-->>Student: course back in place, reason shown
  else allowed
    Route->>Plan: add / setTerm / remove (writes data/plan.json)
    Route-->>State: 201 / 200 / 204
    State->>Route: GET /api/me/dashboard
    State-->>Page: notify listeners (search rows too)
    Page-->>Student: redrawn tree and requirements
  end
```

## Design notes
* **Plain data vs. classes.** A type is a `struct` when any value of its fields is valid (`Course`,
  `CourseRecord`, `AuditData`). It is a `class` when it protects a rule: `Courses` keeps codes
  normalized and unique, `Student` validates records and derives totals, `StudentStore` serializes
  access to the current student.
* **Free functions for transformations.** Loading, parsing, auditing and building JSON are
  functions from inputs to outputs with no state. They are grouped by file (the `«utility»`
  classes) and tested directly.
* **One direction of dependency.** catalog depends on nothing in the project; student uses catalog;
  advisor uses both; server uses all three. The scraper shares only the catalog types. The
  frontend depends on the HTTP API only.
* **The server decides, the page asks.** Every plan rule runs in `checkPlacement` on the server.
  The frontend only chooses what to offer (plannable terms) and words the answers, so the rules
  live in one place.
* **One shared copy of the plan.** `plan-state.ts` holds the dashboard data for every part of the
  page; a change made in search shows in the tree at once, and the reverse.
* **Pure layout, thin drawing.** In the frontend, `layoutTree` computes every coordinate without
  touching the page, so its rules (chains stay in one lane, dashed edges into unfinished courses)
  are unit-tested; `plan-tree.ts` only paints the result.

## Keeping the diagrams current
* Change a diagram in the same branch as the code it describes.
* The headers in `src/` and the exports in `web/src/` are the reference; a member that appears
  here but not in the code is a mistake in this document.
* Preview: GitHub draws Mermaid automatically. In VS Code, open the Markdown preview
  (`Cmd+Shift+V`); if diagrams appear as code, install the "Markdown Preview Mermaid Support"
  extension.
