# UMB Degree Advising

A degree-progress advisor for the UMass Boston Computer Science B.S. A student uploads the degree
audit PDF from WISER; the system reads every course, grade and requirement verdict from it, compares
them with the degree rules, and shows what is done, what is in progress and what remains, with a
term-by-term plan tree that draws prerequisite links. The student plans future terms in that tree:
add a course from search, drag it to another term, remove it; the server checks every
prerequisite.

The backend is C++17 (catalog, student, Advisor, HTTP server). The frontend is TypeScript built with
Vite. The catalog of courses and rules comes from the UMB web pages (through a scraper) and from
files the team maintains by hand.

## Table of contents
* [Background](#background)
* [Requirements](#requirements)
* [What it does](#what-it-does)
* [How the project answers the brief](#how-the-project-answers-the-brief)
* [Architecture](#architecture)
* [Repository layout](#repository-layout)
* [Build](#build)
* [Run](#run)
* [Refresh the catalog](#refresh-the-catalog)
* [Test](#test)
* [Documentation](#documentation)
* [Data and privacy](#data-and-privacy)
* [Known limitations](#known-limitations)
* [Contributing](#contributing)

## Background
Academic advisors help students check their progress toward graduation by comparing completed
courses with degree requirements, prerequisites, credit minimums and other program rules, much of
it by hand. This project builds a system that does that comparison. The original assignment text is
in [doc/project-brief.md](doc/project-brief.md).

## Requirements

|Tool|Version|Used for|Install on macOS|Install on Windows (WSL 2, Ubuntu)|
| --- | --- | --- | --- | --- |
|C++ compiler|C++17 (Apple Clang, GCC or Clang)|backend|`xcode-select --install`|`sudo apt install build-essential`|
|CMake|3.15 or later|build|`brew install cmake`|`sudo apt install cmake`|
|libcurl|any recent|scraper|included with macOS|`sudo apt install libcurl4-openssl-dev`|
|Poppler (`pdftotext`)|any recent|reading uploaded audits|`brew install poppler`|`sudo apt install poppler-utils`|
|Node.js|22.12 or later (23 works)|frontend build and tests|`brew install node`|`nvm install 22` (see below)|
|Git|any recent|getting the code|included with the Xcode tools|`sudo apt install git`|
|Internet access|first build only|CMake downloads GoogleTest, nlohmann/json and cpp-httplib|||

Without Poppler everything works except uploading an audit, which then answers with a message
saying to install it.

### Windows: use WSL 2
The server uses POSIX functions (`posix_spawn` in `src/server/pdf_text.cpp`, `localtime_r` in
`src/server/app.cpp`) that the Windows compiler does not provide, so the project does not build
natively on Windows. It builds and runs unchanged in WSL 2, the Linux environment built into
Windows 10 and 11. Every command in this README then works as written, in the Ubuntu terminal.

1. In PowerShell opened as administrator: `wsl --install`, then restart. This installs Ubuntu.
2. Open **Ubuntu** from the Start menu and create the Linux user it asks for.
3. Install the tools: `sudo apt update`, then the `sudo apt install ...` commands in the table.
4. Install Node.js with nvm, because the Ubuntu package is too old: follow the install command at
   https://github.com/nvm-sh/nvm, open a new Ubuntu terminal, then run `nvm install 22`.
5. Clone the repository inside the Linux file system (for example `~/projects`), not under
   `/mnt/c`, where builds are much slower.

The pages open in your normal Windows browser at the same addresses (`http://localhost:5173`).
In VS Code, install the **WSL** extension and run `code .` from the Ubuntu terminal to edit the
project there.

## What it does

|Feature|Where|Status|
| --- | --- | --- |
|Upload a degree audit PDF; see every course read from it, checked against the audit's own totals|Degree Audit page|Implemented|
|Dashboard: credits, GPA, requirements left, expected graduation|Dashboard|Implemented|
|Plan tree: courses by term in bands (CS, Math and Science, General Education), with prerequisite links|Dashboard|Implemented|
|Full degree requirements in four groups, filterable by status|Dashboard|Implemented|
|Course search by code or title, with filters, from the navbar (`Cmd+K` / `Ctrl+K`)|every page|Implemented|
|Plan future courses: `+ Add` from search, drag between terms (or ← →), remove (✕ or Delete); the server checks prerequisites and explains a refusal|Dashboard, search|Implemented|
|Courses registered for a coming term (in progress on the audit) join the plan on upload|Degree Audit upload|Implemented|
|Planned courses that lost a prerequisite are marked in red with the reason|Dashboard|Implemented|

## How the project answers the brief
The brief asks the team to decide the questions below. Each answer points to where it is
implemented and documented.

|Question from the brief|How the project answers it|Where|
| --- | --- | --- |
|How students and courses are represented|A **course** is plain data (code, category, area, title, credits, prerequisites, co-requisites, note). The **catalog** (`Courses`) stores each course once under its normalized code (`CS 310` and `cs310` are the same course). A **student** (`Student`) holds course records (course, term, grade, credits, completed or in progress, UMB or transfer); credits, standing and GPA are always computed from the records.|`src/catalog`, `src/student`; [UML](doc/UML.md)|
|How degree requirements are represented|Not a list of courses. `catalog/major_requirements.json` describes the major as **versions** (declared before or after Spring 2023). Each version has core courses where an item can be a choice ("CS451 or CS651"), elective rules ("2 from this list"), math and science courses, and science electives. General education adds required courses, distribution rules per area (for example "2 courses in AR/HU, at least 1 of each") and audit-only requirements such as the Diversity requirement.|`catalog/major_requirements.json`; [data contract](doc/data-contract.md#major_requirementsjson)|
|How prerequisite relationships work|Each course lists **prerequisites** (all completed in an earlier term) and **co-requisites** (same term or earlier). Alternatives and minimum grades are kept as a note shown to the student. The loader rejects prerequisites that point to unknown courses or form a cycle. The plan tree draws every prerequisite as a link. When a course is planned or moved, the server refuses a term before its prerequisites and names what is missing; removing a prerequisite is allowed, and the courses that lose it are marked.|`catalog/course_details.json`, `checkCourseReferences`, `checkPlacement`, `web/src/layout-tree.ts`|
|What counts as satisfying a requirement|A course with a credit-earning grade (D- or better, P, or transfer credit) completes it; a course in progress marks it in progress. For a choice, the best alternative counts. Inside the major each course counts once (core first, then electives); a course may also count toward a distribution area. Requirements course data cannot check (First-Year Seminar, Diversity, Writing Proficiency) take the degree audit's verdict; the First-Year Seminar is waived from Sophomore standing.|`src/advisor/advisor.cpp`|
|How repeated or incomplete courses are treated|A repeated course earns credit once, from its best attempt. F, W and I earn no credit and do not satisfy anything; an in-progress course (IP on the audit) counts as in progress. GPA counts every graded attempt at UMB; the university's repeat policy is not modelled yet.|`Student::creditsCompleted`, `Student::gpa`|
|What information is shown to an advisor|What was read from the audit, with any difference from the audit's own totals; credits, GPA, standing and expected graduation; every requirement grouped as Major Core, Mathematics and Science, General Education and Electives, with its status; a plan tree of all terms with prerequisite links; and the assumptions behind the numbers.|Degree Audit and Dashboard pages|
|What rules apply when program requirements change|Each change to the major is a new **version** in `major_requirements.json`, and a student follows the version matching when they declared the major (the catalog year, since the audit does not print the declaration). Requirements are data: updating them needs no code change, and the loader checks every course they name.|`versionFor`; [data contract](doc/data-contract.md#major_requirementsjson)|

## Architecture

```
 UMB pages ──► scraper ──► catalog/*.json ◄── team (hand-maintained files)
                                │ loaded at startup
 audit PDF ──► web page ──► advisor server (C++) ──► catalog · student · Advisor
                   ▲              │
                   └── JSON API ──┘
```

* **catalog** (`src/catalog`): courses, course codes, terms, major rules, loading the JSON files.
* **student** (`src/student`): course records, GPA and standing; the degree-audit parser.
* **advisor** (`src/advisor`): the status of every requirement for one student.
* **server** (`src/server`): the `advisor` program, an HTTP API on `127.0.0.1:8080`.
* **scraper** (`src/scraper`): the `scraper` program, which refreshes two catalog files.
* **web** (`web/`): the pages, in TypeScript.

The diagrams are in [doc/UML.md](doc/UML.md) and the exact data shapes in
[doc/data-contract.md](doc/data-contract.md).

## Repository layout

```
catalog/        catalog data: two scraped files, two maintained by hand
data/           the uploaded student (created at run time, git-ignored)
doc/            data contract, UML, design, project brief
src/
  catalog/      courses, codes, terms, major rules, loaders
  student/      student records, degree-audit parser
  advisor/      requirement status
  server/       the advisor program (HTTP API)
  scraper/      the scraper program
test/           C++ tests, same folders as src/, plus fixtures/
web/            frontend (Vite + TypeScript)
CMakeLists.txt  builds the programs and the C++ tests
```

## Build

```bash
# C++: the advisor and scraper programs and the tests
cmake -S . -B build
cmake --build build

# Frontend dependencies, once
cd web && npm install && cd ..
```

`cmake -S . -B build` configures the project into `build/`; run it again after adding or moving
source files. `cmake --build build` compiles.

## Run

### Development: two terminals
The C++ server and the web page run as two separate programs, each in its own terminal, and both
stay running while you work. Open two terminals, both in the project folder:

* **macOS Terminal:** `Cmd+T` opens a second tab.
* **Windows Terminal (WSL):** `Ctrl+Shift+T`, or the down arrow next to the tab and **Ubuntu**.
* **VS Code:** **Terminal > New Terminal**, then the split button (or `Cmd+\` / `Ctrl+Shift+5`).

**Terminal 1: the C++ server** (API on http://127.0.0.1:8080)

```bash
cmake --build build        # rebuild after any C++ change
./build/advisor            # from the project root; keep it running
```

It prints `Listening on http://127.0.0.1:8080` and waits. To pick up a C++ change, stop it with
`Ctrl+C`, run both lines again.

**Terminal 2: the web page** (on http://localhost:5173)

```bash
cd web
npm run dev                # keep it running
```

It prints `Local: http://localhost:5173/`. It reloads the page by itself when a file in `web/src`
changes, and forwards every `/api` request to terminal 1. Stop it with `Ctrl+C`.

Then open http://localhost:5173 in a browser, go to **Degree Audit**, and drop a degree audit PDF.
A synthetic one is in `test/fixtures/pseudo-audit_1.pdf`. Then open **Dashboard**.

If the page says it cannot reach the advisor server, terminal 1 is not running (or was started
on another port).

### One program
For a demo, build the page once and let the C++ server serve both the page and the API, in a
single terminal:

```bash
cd web && npm run build && cd ..
./build/advisor            # open http://127.0.0.1:8080
```

|Option|Default|Meaning|
| --- | --- | --- |
|`--data DIR`|`catalog`|Folder with the catalog JSON files.|
|`--web DIR`|`web/dist`|Built frontend to serve; skipped if missing.|
|`--port N`|`8080`|Port on `127.0.0.1`.|
|`--student FILE`|`data/student.json`|Where the parsed audit is kept.|

Run `./build/advisor` from the project root so the default paths resolve. On start it prints the
number of courses loaded and every data problem it found (the known one is BC290; see
[Known limitations](#known-limitations)).

## Refresh the catalog

```bash
./build/scraper
```

The scraper fetches the UMB pages (with a pause between requests) and rewrites
`catalog/cs_courses.json` and `catalog/gen_ed_requirements.json`. It never touches the two
hand-maintained files, `catalog/course_details.json` and `catalog/major_requirements.json`.
Restart `advisor` afterwards: the catalog is read once at startup.

## Test

```bash
cd build && ctest                # C++: 236 tests
cd web && npm test               # frontend: 54 tests (plan tree layout, planner logic, shared plan state, filters)
```

* `ctest --output-on-failure` shows the details of a failing test.
* A single C++ suite: `./build/advisor_test`, or `./build/catalog_loader_test --gtest_filter='LoadCoursesTest.*'`.
* The C++ tests read the real catalog files and the synthetic audit in `test/fixtures/`. Tests that
  need `pdftotext` skip themselves when Poppler is missing.
* The frontend tests use Node's built-in test runner, which runs TypeScript directly; there is no
  test library to install.

## Documentation

|Document|Contents|
| --- | --- |
|[doc/data-contract.md](doc/data-contract.md)|Every data file and API endpoint: examples, field definitions, quality rules, service levels.|
|[doc/UML.md](doc/UML.md)|Component, class and sequence diagrams.|
|[doc/design/](doc/design/)|Figma design of the dashboard.|
|[doc/project-brief.md](doc/project-brief.md)|The original assignment.|
|[CHANGELOG.md](CHANGELOG.md)|Changes by version.|

## Data and privacy
* A degree audit contains a student number and grades. The server keeps only the parsed result,
  in `data/student.json`, and the planned courses in `data/plan.json`; git ignores both. The PDF is
  deleted right after its text is read.
* **Remove this audit** on the Degree Audit page deletes the parsed audit and the plan.
* The server listens on `127.0.0.1` only and has no login: do not expose it to a network.
* Never commit a real audit. The test audit is synthetic and marked as such on every page.

## Known limitations
* Planning: requirement slots (`CS4XX`, a distribution area) cannot be planned, only real courses;
  there is no credit limit per term; a dropped course's validity is known only after the server
  answers (no colouring of valid terms while dragging).
* A registration removed from the plan comes back on the next audit upload if the audit still
  lists it.
* Course areas come from the scraped lists; a course outside them (for example ENGL262) does not
  count toward its distribution area even when the audit counts it.
* The audit does not show when the major was declared; the catalog year selects the major version.
* The upper-level residency rule and the 2.0 major GPA rule are loaded but not checked.
* BC290, named by the writing proficiency requirement, is not in the catalog.

The full list is in [Known gaps](doc/data-contract.md#known-gaps).

## Contributing
* Change [doc/data-contract.md](doc/data-contract.md) in the same branch as any change to a data
  file, a JSON field or an endpoint; update [doc/UML.md](doc/UML.md) when classes change.
* Run both test suites before pushing.
* Move files with `git mv` so their history follows them.
* Keep real student data out of the repository.
