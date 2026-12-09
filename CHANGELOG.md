# Change Log
All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](http://keepachangelog.com/)
and this project adheres to [Semantic Versioning](http://semver.org/). While the version is below
1.0.0, a minor version (0.x.0) may change file layouts and interfaces; upgrade notes say what to do.

Each version lists the commits it covers. Sections: **Added** for new features, **Changed** for
changes to existing behavior, **Fixed** for bug fixes, **Removed**, **Security**, and
**Known issues** for limitations at the time of the version.

## [Unreleased]

Requirement explanations and review indicators, plan storage with the plan endpoints, build/PDF
reliability fixes, and documentation updates. Unreleased items are not a new tagged release.

**Upgrade notes:** rebuild both the C++ server and the frontend together. The updated dashboard
expects the explanation fields and `summary.needsReviewCount`. Restart the server after rebuilding.
The server now also keeps `data/plan.json` (git-ignored; change it with `--plan FILE`). Plan entries
carry a new `unmetPrereqs` field, and dashboard terms end with one spare term. **Upload the degree
audit again** after upgrading: courses it shows registered for a coming term are copied into the
plan only on upload.

### Changed
- `summary.creditsInProgress` on the dashboard counts the current term only (15 instead of 24 for
  the test audit); registrations count as planned. The Degree Audit page keeps the audit's totals.
- A planned course the audit shows as taken is shown once, from the audit, also when its term
  becomes the current one.
- The Dashboard and search share one copy of the plan: a change in either shows in both at once.
  The tree keeps its sideways scroll and the requirements card keeps its tab across redraws.
- An empty plan tree (only failed or withdrawn courses, or nothing yet) explains how to add a
  course instead of drawing empty columns.
- `ApiRequestError` declares its fields explicitly, so Node's test runner can load `api.ts`.
- Restructured for reading, same behaviour and tests: the server's routes are split by subject
  (`routes_catalog.cpp`, `routes_student.cpp`, `routes_plan.cpp`, shared `routes.h`), the plan's
  rules (`plan_rules.h`) are apart from its storage (`plan_store.h`), and `dashboardJson` is built
  from named helpers. In the frontend the Dashboard is split into `dashboard-header.ts`,
  `plan-card.ts` and `requirements-card.ts`, a search result into `search-row.ts`, the tree's
  drag, arrow keys and ✕ into `tree-interactions.ts`; `dom.ts` and `termLabel` replace copies.
- `doc/data-contract.md` version 1.3.0: registrations, the planner view of the audit, what
  `summary.creditsInProgress` counts, Q21 and the updated gaps. `doc/UML.md`: plan storage and
  rules, the frontend planner modules, and a sequence for changing the plan. README features,
  test counts and limitations updated.
- Requirement results include `explanation`, `evidenceCourseCodes` and `reviewReasons`.
  Existing status values and degree-rule decisions are preserved.
- The dashboard passes the plan to the Advisor: planned courses appear in `plan` with status
  `planned`, fill requirement items as `planned`, and push expected graduation to at least the last
  planned term. Terms reach the last planned term and end with one spare fall or spring term.
- Uploading a new audit removes planned courses it shows as completed or in progress and lists
  them in `warnings`; deleting the audit deletes the plan too.
- `doc/data-contract.md` updated to version 1.2.0: `data/plan.json` and the plan endpoints are
  Implemented, with `unmetPrereqs`, `dependentCourses`, quality rules Q18 to Q20 and the new gaps.
  `web/src/types.ts` mirrors the new fields.
- The dashboard summary is labeled **Not completed**, retaining the existing non-done count
  and displaying in-progress and manual-review counts alongside it.
- Requirement explanations wrap across lines; the duplicate FYS waiver note is hidden.
- Status tabs exclude items needing review; All and Needs review include those items.
- `doc/data-contract.md` updated to version 1.1.0 with the added fields, filter behavior,
  explanation examples, deployment requirements and current limitations.
- `README.md` rewritten: what the project does, how it answers each question of the assignment
  brief, architecture, folder layout, requirements, build, run, test, privacy and known
  limitations.
- `doc/data-contract.md` restructured: summary, table of contents, notes, and for every data file
  and endpoint an example followed by a definitions table. Adds ownership, a glossary, numbered
  data quality rules (Q1 to Q13), service levels, security and privacy, known gaps and change
  management. Status is written as Implemented or Planned.
- `doc/data-contract.md` corrected where it no longer matched the code: the format of
  `data/student.json`, the `gen_ed` block of `major_requirements.json`, the dashboard `terms`, and
  the fields that are loaded but not enforced yet.
- `doc/UML.md` rewritten for the whole project in Mermaid: component diagram, class diagrams for
  catalog, student and audit, Advisor, server, scraper and frontend modules, and sequence diagrams
  for server startup, audit upload and the dashboard. The previous version covered the scraper only.

### Added
- Plan storage: `PlanStore` keeps the student's planned courses in `data/plan.json`, written
  through a temporary file and a rename. `advisor` takes `--plan FILE`.
- `POST /api/plan/entries`, `PATCH` and `DELETE /api/plan/entries/:id`. Placements are checked by
  `checkPlacement`: catalog course, term after the current one, not already taken or planned,
  prerequisites in an earlier term and co-requisites by the same term, and on a move no planned
  course left before a course it needs. Refusals return 400, 404 or 409 with `unmetPrereqs` or
  `dependentCourses`.
- Removing a planned course that a later one needs is allowed; the dashboard reports the gap in
  the later course's `unmetPrereqs` so the page can warn.
- Tests: placement rules, store round trip and clean-up (`plan_store_test`), dashboard with a plan,
  and the plan routes over HTTP with terms computed from today's date.
- Planning from the page (`web/src`):
  - `+ Add` in search: a term picker of the plannable terms; rows show Completed, In progress,
    `✓ Planned · term` or `+ Add`; a refusal is explained on the row ("Plan CS 240 in an earlier
    term first.").
  - Remove a planned course with its ✕ or Delete. When another planned course needs it, an
    in-page confirmation names that course first. Courses that lost a prerequisite get a red
    outline and ⚠, with the reason in the tooltip.
  - Drag a planned course to another term (mouse, touch, pen), or move it with ← / →. Term
    columns light up while dragging (plannable, blocked, target); a refused drop goes back and
    the reason is shown.
  - `plan-state.ts`: one shared copy of the dashboard data for search and the Dashboard,
    refreshed after every change; `plan-model.ts`: pure planner logic. Both unit-tested.
- Registrations: courses the audit marks in progress for a term after the current one are copied
  into the plan on upload (`PlanStore::importRegistered`), so they can be moved and removed like
  any planned course. `auditThrough` gives the dashboard and the plan checks the audit without
  them, so no course is counted twice.
- `PlannedCourse.credits`: a planned course outside the catalog keeps the credits the audit gives.
- Tests: 236 C++ (registrations, the planner view of the audit, the Advisor's planned credits) and
  54 frontend (planner logic, shared plan state, `columnAt`).
- `.vscode/settings.json`: points the C/C++ extension at `build/compile_commands.json` so the
  editor checks the code as C++17, like the build.
- Explanations and supporting course codes for required courses, elective and distribution
  assignments, and leftover free electives.
- Descriptions of unfilled slots, including the 3-credit assumption behind estimated free-elective slots.
- Review reasons for audit-only requirements without a supplied verdict. Standing-based waivers
  clear missing-verdict review reasons; explicit audit verdicts retain their existing precedence.
- `summary.needsReviewCount` and the dashboard **Needs review** tab.
- `web/src/requirement-filter.ts`, shared by the dashboard and seven tab-filter unit tests.
- Advisor and dashboard JSON tests for evidence, missing versus explicit verdicts, waivers,
  review counts, elective assignments and explanation-field serialization.
- `doc/project-brief.md`: the original assignment text, moved unchanged from the README.

### Fixed
- CMake configuration on versions before 3.24: removed `DOWNLOAD_EXTRACT_TIMESTAMP` arguments
  and enabled CMP0135 conditionally when available (commit `48dbcf0`).
- Explicitly marked asynchronous search calls with `void`, retaining the search function's
  existing request-error handling (commit `2c64846`).
- Added `noEmit` to the shared TypeScript configuration to match the existing build command
  and editor diagnostics (commit `ee9aa9f`).

### Security
- PDF conversion passes an already-open temporary file through standard input rather than
  reopening a generated pathname. Restricts file permissions before writing and uses
  `unique_ptr` with `fclose` for cleanup; checks process setup, output reads and exit status
  (commit `ee9aa9f`).
- Parsed student data is still retained separately in `data/student.json` until replaced or deleted.

### Known issues
- Review reasons currently cover missing audit-only verdicts, not all missing catalog data
  or unsupported degree rules.
- Major GPA enforcement, upper-level residency enforcement, catalog-year assumptions,
  distribution-note constraints and the existing repeat-GPA policy are unchanged.
- Requirement evidence identifies course codes, not the exact attempt, term or grade.
- Free-elective placeholder counts remain estimates using the existing 3-credit assumption.
- Placeholder slots cannot be planned, and there is no credit limit per term.
- While dragging, valid terms are not coloured in advance: the server checks the drop.
- A registration removed from the plan comes back on the next upload if the audit still lists it.
- PDF conversion still has no execution timeout or extracted-text size limit.

## [0.4.0] - 2026-11-30

Files reorganized by subject. Commits: `c5276f4`, `bc42137`.

**Upgrade notes:** re-run `cmake -S . -B build` (the source folders changed), and close editor tabs
of moved files so an old tab cannot recreate a file at its former path.

### Changed
- The four catalog JSON files moved to `catalog/`. The scraper writes there, and `advisor` reads
  from there by default (`--data catalog`).
- Backend sources grouped by subject: `src/catalog` (courses, codes, terms, major rules, loaders),
  `src/student` (student, audit parser), `src/advisor`. Tests mirror the same folders.
- All moves made with `git mv`, so file history follows each file.
- CMake lists the three backend folders as include paths, so no `#include` changed. Tests get
  `CATALOG_DIR` for the catalog files, next to `PROJECT_DIR`.

## [0.3.0] - 2026-11-30

Degree rules, the Advisor, degree-audit upload, the dashboard and the plan tree. Commit: `f7f6302`.

**Upgrade notes:** install Poppler (`brew install poppler`) to upload audits.

### Added
- `major_requirements.json` (hand-maintained), from the CS department page: the two versions of the
  major (declared before Spring 2023, and Spring 2023 or later), core courses with alternatives
  ("CS451 or CS651"), 2 CS electives, math and science courses, science electives, 120 credits to
  graduate, and general education (required courses, distribution program, audit-only
  requirements).
- First-Year Seminar waived from Sophomore standing (`waived_from_standing`), unless the audit
  gives its own verdict.
- `terms`: term ids (`2026FA`), ordering, labels, conversion from audit terms (`26FL`, `2024FL`),
  current term, next regular term, academic year.
- `major`: `versionFor` picks the major version for a student; `satisfiesItem`.
- `Student::gpa()`: UMB GPA from letter grades, weighted by credits. `StudentInfo::declaredTerm`.
- **Advisor** (`auditStudent`): status of every requirement in four groups (Major Core,
  Mathematics and Science, General Education, Electives). Each course counts once inside the major;
  distribution areas are filled per area first; leftover courses become free electives; `FREE`
  slots cover the credits still missing; audit-only requirements take the audit's verdict.
- **Degree-audit parser** (`parseAuditText`): name, student number, program, catalog year, every
  course line (transfers, in progress, duplicates across sections), requirement verdicts, and the
  audit's own totals. `crossCheck` compares computed credits and GPA with the audit's.
- `pdfToText`: runs `pdftotext -layout` without a shell on a private temporary file, deleted
  right after.
- `StudentStore`: keeps the parsed audit in memory and in `data/student.json`; thread-safe; saves
  through a temporary file and rename.
- Endpoints: `POST /api/me/audit` (upload, 5 MB limit), `GET /api/me`, `DELETE /api/me/audit`,
  `GET /api/me/dashboard`.
- **Degree Audit page**: drop zone (drag, click or keyboard), parsed results with cross-check marks,
  requirement verdicts, course table, replace and remove.
- **Dashboard page**: welcome header, credits / GPA / requirements-left cards, Full Degree
  Requirements card with four columns and status tabs, "upload your audit" card when none exists.
- **Plan tree**: `layoutTree` computes lanes, bands and prerequisite edges (a chain stays in one
  lane; edges into unfinished courses are dashed); `plan-tree.ts` draws it as SVG with year and
  term headers and a NOW marker.
- Hash routing in the frontend (`#/`, `#/audit`); the Degree Audit navbar item is enabled.
- Synthetic test audit `test/fixtures/pseudo-audit_1.pdf` and its extracted text.
- Tests: terms, major, Advisor, audit parser, GPA, student store, upload endpoints, dashboard
  (C++), and 11 plan-tree layout tests run with Node's built-in test runner (`npm test`).

### Changed
- `GET /api/health` reports problems in `major_requirements.json` too.
- The Advisor accepts an in-progress verdict for audit-only requirements (Diversity), not only done.

### Security
- The uploaded PDF is not retained after temporary conversion; `data/` is git-ignored because it holds personal data.
- The Degree Audit page shows only the last four digits of the student number.
- Vitest was not adopted: the versions without known vulnerabilities do not support Node 23. The
  frontend tests use Node's built-in test runner instead, with no added dependency.

### Known issues
- Course areas come from the scraped lists only; courses outside them (ENGL262, MUSIC106) do not
  fill their distribution areas even when the audit counts them.
- The audit does not print when the major was declared; the catalog year selects the version.
- The upper-level residency rule and the 2.0 major GPA rule are loaded but not checked.
- GPA counts every attempt of a repeated course.
- Planning future courses (add, drag, prerequisite check) is not built.

## [0.2.0] - 2026-11-26

Hand-maintained course details, the HTTP server, the web frontend and course search.
Commits: `ce5394c`, `e2d0aec`, `471a580`.

**Upgrade notes:** run `npm install` in `web/` once. Start `./build/advisor` and `npm run dev`
in `web/` (see the README).

### Added
- `course_details.json` (hand-maintained): titles, credits, prerequisites, co-requisites and notes
  for 55 courses, including the CS341L lab. Kept in its own file because the scraper rewrites
  `cs_courses.json` on every run and would erase hand-added data.
- `Course::coreqs` and `Course::note`; `Courses::merge` handles both.
- `loadCourseDetails` merges `course_details.json` into the catalog (524 courses in total).
- `checkCourseReferences`: every prerequisite and co-requisite must exist; prerequisites must not
  form a cycle.
- `subjectOf` and `Courses::search`: exact code first, then code prefix, then titles whose words
  start with every query word.
- **`advisor` server** (cpp-httplib), on `127.0.0.1:8080`: `GET /api/health`,
  `GET /api/courses` (search with `q`, `subject`, `group`, `limit`), `GET /api/courses/:code`,
  JSON errors for unknown routes, and the built frontend from `web/dist`.
- **Web frontend** in `web/` (Vite + TypeScript): page shell and navbar from the Figma design,
  design tokens, typed API client, and the navbar course search (results dropdown, filter pills,
  `Cmd+K` / `Ctrl+K`, Esc to close).
- `doc/data-contract.md`: the data files and the HTTP API.
- `doc/design/`: dashboard design export and UMB logo.
- Tests: course details, references and cycles, search, server routes over HTTP.

### Changed
- `CMAKE_EXPORT_COMPILE_COMMANDS` turned on so the editor finds the downloaded headers.

### Fixed
- Dangling references in the course details: CS641 and MATH470 moved into notes; CS341L added as a
  course.

### Security
- Vite pinned to 7.3.8: earlier versions let other websites read from the development server.
- The server listens on `127.0.0.1` only.

## [0.1.0] - 2026-11-24

Scraper separated from the advising backend, and the backend's course catalog loaded from the JSON
files the scraper wrote. Branch `yanmoise/story-8-storing-student`. Commits: `a4a1edc`, `1f251c3`.

**Upgrade notes:** re-run `cmake` once: the source layout and target names changed (see Changed).

### Added
- `catalog_loader.cpp` to read from both `cs_courses.json` and `gen_ed_requirements.json`.
  The only backend code that knows about JSON.
  - `loadCourses` builds one catalog from both files (523 courses with the current data).
  - `loadGenEd` reads the general education requirements, course codes normalized.
  - `loadDistributionRules` reads how many distribution courses each program needs.
  - `checkLinks` reports requirements that name a course missing from the catalog.
  - Problems (missing file, invalid JSON, bad or conflicting entry) are collected in an
    error list instead of stopping the load.
- `courses.cpp`: class `Courses`, the course catalog. Each course is stored once, keyed by
  its normalized code, and can be found by any spelling (`"cs 110"`, `"CS110"`).
  - `add(course)` stores a new course; rejects malformed codes and duplicates.
  - `merge(course)` combines a course listed in more than one place: fills missing fields,
    keeps the stronger category (CS > DISTRIBUTION > GEN_ED), and rejects real conflicts
    (e.g. area MT vs NS) without changing anything.
  - `find`, `contains`, `size`, `all`, `inCategory`, `inArea` for lookups.
- `student.cpp`: `Student` class and `CourseRecord` struct, a student's course history from
  the degree audit. Credits and class standing are always computed from the records.
- nlohmann/json 3.11.3, downloaded by CMake like GoogleTest; used only by the backend.
- Tests: `courses_test.cpp` (14) and `catalog_loader_test.cpp` (16), using small sample files
  and the real JSON files. 56 tests in total, all passing.

### Changed
- `struct Course`: added `name`, `credits` and `prereqs`. They come after the existing fields and
  have defaults, so the scraper code did not need to change. A CS course can now also carry a
  distribution area (CS110 is CS and counts toward MT).
- Scraper separated from the backend: scraper files moved to `src/scraper/` and their tests to
  `test/scraper/`. The backend stays in `src/` and cannot include scraper headers.
- `CMakeLists.txt` builds from folders instead of file lists: `src/*.cpp` is the `backend`
  library, `src/scraper/*.cpp` the scraper. Every `test/*_test.cpp` and
  `test/scraper/*_test.cpp` becomes a test automatically; new files need no CMake edit.
- The scraper program is now called `scraper` (was `advisor`), keeping `advisor` free for the
  advising program.

### Fixed
- `struct Course`: `category` had no default value, so a default-constructed course held
  garbage. It now defaults to `GEN_ED`.

### Removed
- Stray tracked file `origin/yanmoise/story-9/course-json`.

### Known issues
- BC290 is not in the catalog. The writing proficiency requirement allows it for College of
  Management students, but the scraper only collects CS, gen-ed and distribution courses.
  `checkLinks` reports it, and `CheckLinksTest.RealFilesLinkUpExceptBC290` expects exactly
  this one gap.
- Course `credits` and `prereqs` are empty for now: the JSON files do not contain them yet
  (resolved in 0.2.0 by `course_details.json`).

[Unreleased]: https://github.com/YanWirdiny/proj6-student-advising-degree-process/compare/bc42137...HEAD
[0.4.0]: https://github.com/YanWirdiny/proj6-student-advising-degree-process/compare/f7f6302...bc42137
[0.3.0]: https://github.com/YanWirdiny/proj6-student-advising-degree-process/compare/471a580...f7f6302
[0.2.0]: https://github.com/YanWirdiny/proj6-student-advising-degree-process/compare/1f251c3...471a580
[0.1.0]: https://github.com/YanWirdiny/proj6-student-advising-degree-process/compare/3ca27ee...1f251c3
