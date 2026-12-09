# TODO

What is left to do, lined up with the GitHub project board
([student-advising-degree-process](https://github.com/users/YanWirdiny/projects/2)). Tickets appear
in board priority order: Must, then Should, then Could, then Information. Each ticket lists what is
done (with the commits that did it), what remains, and the questions the team still has to answer.

Last reviewed: 2026-12-09, against commit `400d104` plus the uncommitted planner work on
`yanmoise/feature/add-from-search`.

## Table of contents
* [Summary](#summary)
* [Must](#must)
* [Should](#should)
* [Could](#could)
* [Information tickets](#information-tickets)
* [Work not on the board](#work-not-on-the-board)
* [Board housekeeping](#board-housekeeping)
* [Code defense preparation](#code-defense-preparation)

## Summary

|Ticket|Title|Board column|Actual state|
| --- | --- | --- | --- |
|[#10](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/10)|Comparing student progress to degree requirements|Backlog (Must)|Mostly built|
|[#12](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/12)|Changing degree requirements|Backlog (Must)|Partly built|
|[#13](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/13)|Identify prerequisite bottlenecks|Backlog (Must)|Not started|
|drafts|Project Goal, Stakeholder list|Backlog (Must)|Covered by #11 and the README|
|[#1](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/1)|Scope course and major requirement data|Backlog (Should)|Done in practice|
|[#14](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/14)|Creating Degree Plans|Backlog (Should)|Plan storage built; ordering algorithm not started|
|[#3](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/3)|Architecture|Ready|Mostly documented|
|[#5](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/5)|Academic Plan|Backlog (Could)|Mostly built|
|[#6](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/6)|Four year plan approval and comment|Backlog (Could)|Not started|
|[#4](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/4)|Advising appointment and scheduling|Backlog (Could)|Not started|
|[#16](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/16)|Personalized Academic Activity Recommendations|Backlog (Could)|Not started|
|[#8](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/8)|Storing student data|Done|Done|
|[#9](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/9)|Storing degree requirement data|Done|Done, except admin editing|
|[#19](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/19)|Sub-Issue: Course Class|In Review|Replaced by another design|
|[#17](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/17)|Nonfunctional Requirements|Information|Performance not measured|
|[#15](https://github.com/YanWirdiny/proj6-student-advising-degree-process/issues/15)|Questions and assumptions|Information|Two questions open|

## Must

### #10 Comparing student progress to degree requirements
**Done** (`f7f6302`): audit upload and parsing, the Advisor (`auditStudent`), `GET /api/me/dashboard`,
the Dashboard page with remaining requirements in four groups. Acceptance criteria 1 (run an audit
from a student file and the degree files) and 2 (a meaningful progress tracker) are met.

**Remaining**
- [ ] Acceptance criterion 3: a special case when the student meets every requirement. Add an
      "all requirements met" result to the Advisor (every item done and credits at least 120) and
      show it on the Dashboard.
- [ ] Read distribution areas from the audit (`+ HUMANITIES ... ENGL 262`) so courses outside the
      scraped lists fill their area. Today AR and HU show as remaining for the pseudo-audit.
- [ ] Tick the acceptance criteria on the ticket.

**Questions**
- The ticket is written for an advisor. The system shows one student (the uploaded audit). Does
  an advisor need to switch between several students?

### #12 Changing degree requirements
**Done** (`f7f6302`): requirements are data (`catalog/major_requirements.json`), so changing them
needs no recompiling. The "how are enrolled students affected" question is answered by versions:
a student follows the version matching when they declared the major (the catalog year, until the
audit provides the declaration term). Documented in the data contract.

**Remaining**
- [ ] Decide how an administrator edits requirements: keep editing the JSON file (and document the
      procedure), or build an admin page or endpoint.
- [ ] Apply a change without restarting the server (a reload endpoint, or reading the files again
      when they change). Today a restart is needed.
- [ ] Add a test that changes a rule and checks the next audit reflects it (also the verification
      of the maintainability requirement in #17).
- [ ] Tick the acceptance criteria that are met.

### #13 Identify prerequisite bottlenecks
Assigned to 8bitavocado. **Not started.** What it needs already exists: the prerequisite graph in
`catalog/course_details.json` and the student's remaining requirements from the Advisor.

**Remaining**
- [ ] Algorithm: for each course the student still needs, count how many other remaining courses
      depend on it, directly or through a chain (CS310 unlocks most 400-level courses). Rank by
      that count.
- [ ] Show the top courses on the Dashboard ("Take these first"), with the reason.
- [ ] Non-course requirements named by the ticket: enforce the upper-level residency rule
      (`min_upper_level_at_umb`) and the 2.0 major GPA (`min_major_gpa`), both loaded but not checked.
- [ ] Tests with a small catalog where the expected ranking is known.

**Questions**
- Split the work with 8bitavocado: algorithm (backend) and display (frontend)?

### Draft items: Project Goal, Stakeholder list
- [ ] Merge their text into #11 (which already holds the goal and stakeholders) and delete the drafts.

## Should

### #1 Scope course and major requirement data
**Done in practice**: the scraper and the four catalog files (`a4a1edc`, `ce5394c`, `f7f6302`),
defined in [data-contract.md](data-contract.md).

**Remaining**
- [ ] Record on the ticket that the team chose JSON files instead of a database, and why (small,
      read-only data; versioned in git; editable by hand). Then move it to Done.
- [ ] BC290 is not in the catalog (reported at every start).

### #14 Creating Degree Plans
**Done**: an estimate of the expected graduation term (`expectedGraduation`, 15 credits per term),
now never earlier than the last planned term. Plan storage (`400d104` and the planner branch):
`data/plan.json`, `POST`, `PATCH`, `DELETE /api/plan/entries` with server-side checks
(`checkPlacement`); courses registered for a coming term join the plan on upload.

**Remaining**
- [x] Plan storage: `data/plan.json` and the endpoints `POST`, `PATCH`, `DELETE /api/plan/entries`.
      Shared with #5.
- [ ] Algorithm that orders the remaining courses into future terms: prerequisites in earlier
      terms, co-requisites together, a credit limit per term, bottleneck courses first (from #13).
- [ ] Semesters remaining computed from that plan instead of the estimate.

### #3 Architecture
**Done** (`7a1ed22`): architecture diagrams in [UML.md](UML.md); the data contract covers static vs.
per-student data, what loads at startup vs. on demand, and the main requests.

**Remaining**
- [ ] Write down the two missing answers: acceptable response times, and the complexity of the
      audit (roughly courses taken times requirement items) and of search (linear in the catalog).
- [ ] Create the follow-up tickets (acceptance criterion 3), for example from this file.
- [ ] Move the ticket from Ready to Done once the team approves the answers.

## Could

### #5 Academic Plan
**Done**: the courses and prerequisites are a directed graph (each course a node, each prerequisite
an edge), drawn as the plan tree (`f7f6302`). The student plans in that tree (planner branch):
`+ Add` from search, drag between terms or ← →, remove with ✕; refusals are explained; courses
that lost a prerequisite are marked in red.

**Remaining**
- [x] Plan storage (see #14).
- [x] Drag a course into a future term, and `+ Add` from search.
- [x] Refuse or highlight a course placed before or in the same term as a prerequisite, and name
      the missing prerequisite. (Both: placing is refused with the missing course named; removing
      a prerequisite is allowed and the courses that lose it are highlighted.)
- [ ] Flag a course that does not count toward the degree.
- [ ] Credit overload per term.

**Questions**
- What is the overload limit (credits per term)? The ticket does not give one.

### #6 Four year plan approval and comment
**Not started.** Needs plan storage (#14) and a way to tell a student from an advisor (there is no
login today).

### #4 Advising appointment and scheduling
**Not started.** Needs advisors, availability, booking and email confirmations: a separate data
model from the degree audit.

### #16 Personalized Academic Activity Recommendations
**Not started.** Needs a source of activities (university websites) and interest areas.

## Information tickets

### #8 Storing student data (Done)
Matches the code: `Student` and `CourseRecord`, `data/student.json` written on upload and read back
after a restart (`044e28b`, `36edf68`, `f7f6302`); documented in the data contract and UML.
- [ ] Tick the three acceptance criteria on the ticket.

### #9 Storing degree requirement data (Done)
Matches the code except "an administrator is able to create and update degree requirements",
which today means editing JSON by hand (see #12).
- [ ] Tick the criteria that are met; note the admin editing point.

### #19 Sub-Issue: Course Class (In Review)
The ticket asks for a Course class with printing, equals and compare. The team built `Course`
(plain data) and `Courses` (the catalog, with tests) instead; PR #21 was not merged. The reasons
are in the UML design notes.
- [ ] Decide with 8bitavocado: update the ticket to describe `Course` and `Courses` and close it,
      or close it as superseded.

### #17 Nonfunctional Requirements
|Requirement|State|
| --- | --- |
|Data reliability: records survive a restart|Met, tested (`StudentStoreTest.SaveLoadClear`).|
|Performance: audit in under 2 s with 200 records and 100 rules|**Not measured.**|
|Maintainability: requirement changes need no recompiling|Met; a restart is still needed (see #12).|

- [ ] Add a timing test: a generated student with 200 course records against the real rules,
      asserting the audit finishes in under 2 seconds. Record the machine and the result.

### #15 Questions and assumptions
Most questions are answered in the README ("How the project answers the brief").
- [ ] Answer on the ticket: "Are all classes available every semester?" There is no offering data
      yet; the system assumes every course is available.
- [ ] "Take N classes at level X00 or higher" is not modelled; the upper-level rule is loaded but
      not checked (see #13).

## Work not on the board
- [ ] Verify on the catalog pages: whether "CS437 CS438" on the department page are two electives,
      and the exact title and credits of CS341L.
- [ ] GPA repeat policy: today every attempt of a repeated course counts.
- [ ] Distribution rule notes are shown but not enforced (for example "Calculus II or higher").
- [ ] `satisfies` in course search is always `null`; fill it from the Advisor.
- [ ] Native Windows build (deferred; WSL 2 works). Recommended route: the poppler-cpp library.

## Board housekeeping
For the board owner; reading access is not enough to change it.
- [ ] Move #10 and #12 out of Backlog (work has started).
- [ ] Move #1 to Done with the JSON decision noted.
- [ ] Resolve #19 (see above).
- [ ] Merge the two drafts into #11.
- [ ] Tick the met acceptance criteria on #8, #9 and #10.
- [ ] Reference tickets in commit messages or pull requests from now on (`Refs #13`, `Closes #10`)
      so the board links to the code.

## Code defense preparation
To fill in together.
- [ ] A clean run from a fresh clone, following the README only.
- [ ] Both test suites passing (`ctest`, `npm test`).
- [ ] A demo script: upload the pseudo-audit, read the Degree Audit page, the Dashboard, the plan
      tree, search.
- [ ] Explanations ready for the main design decisions: struct vs. class, JSON files instead of a
      database, the Advisor's matching order, versions for changing requirements, pure layout vs.
      drawing, why the PDF is never stored.
- [ ] Known limitations and how each would be fixed.
