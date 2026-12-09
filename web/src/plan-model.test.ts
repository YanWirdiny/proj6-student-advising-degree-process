// Run with `npm test` (Node's built-in test runner; Node strips the TypeScript types).
import { test } from "node:test";
import assert from "node:assert/strict";
import { adjacentTerm, courseState, dependentsOf, listCodes, plannableTerms, refusalMessage, termForDate, termLabel, termOrder,
         unmetText } from "./plan-model.ts";
import type { Course, PlanEntry, Term } from "./types.ts";

function terms(ids: string[], current?: string): Term[] {
  return ids.map((id) => ({ id, label: id, year: 1, academicYear: "", isCurrent: id === current }));
}

function entry(code: string, termId: string, status: PlanEntry["status"], id = `${code}:${termId}`): PlanEntry {
  return { id, courseCode: code, termId, status, isPlaceholder: false, group: "cs", unmetPrereqs: [] };
}

// ---- terms ----

test("termOrder sorts terms in calendar order and rejects malformed ids", () => {
  assert.ok(termOrder("2027WI") < termOrder("2027SP"));
  assert.ok(termOrder("2027SP") < termOrder("2027SU"));
  assert.ok(termOrder("2027SU") < termOrder("2027FA"));
  assert.ok(termOrder("2027FA") < termOrder("2028WI"));
  assert.equal(termOrder("2027XX"), -1);
  assert.equal(termOrder(""), -1);
});

test("termForDate follows the server's months", () => {
  assert.equal(termForDate(new Date(2027, 0, 15)), "2027WI");    // January
  assert.equal(termForDate(new Date(2027, 1, 1)), "2027SP");     // February
  assert.equal(termForDate(new Date(2027, 4, 31)), "2027SP");    // May
  assert.equal(termForDate(new Date(2027, 5, 1)), "2027SU");     // June
  assert.equal(termForDate(new Date(2027, 7, 31)), "2027SU");    // August
  assert.equal(termForDate(new Date(2027, 8, 1)), "2027FA");     // September
});

test("termLabel: the term's label, or the id when the term is not a column", () => {
  const list: Term[] = [{ id: "2027SP", label: "Spring 2027", year: 1, academicYear: "", isCurrent: false }];
  assert.equal(termLabel(list, "2027SP"), "Spring 2027");
  assert.equal(termLabel(list, "2027SU"), "2027SU");
});

test("plannableTerms: only the terms after the current one", () => {
  const list = terms(["2026SP", "2026FA", "2027SP", "2027FA"], "2026FA");
  assert.deepEqual(plannableTerms(list).map((t) => t.id), ["2027SP", "2027FA"]);
});

test("plannableTerms: no current column (summer session) falls back to today's date", () => {
  const list = terms(["2027SP", "2027FA", "2028SP"]);   // nothing marked current
  const july = new Date(2027, 6, 10);                    // 2027SU
  assert.deepEqual(plannableTerms(list, july).map((t) => t.id), ["2027FA", "2028SP"]);
});

test("plannableTerms: nothing left to plan", () => {
  assert.deepEqual(plannableTerms(terms(["2026SP", "2026FA"], "2026FA")), []);
});

// ---- course state ----

test("courseState: a course not in the plan is free", () => {
  assert.deepEqual(courseState("CS310", [entry("CS110", "2025FA", "done")]), { kind: "free" });
});

test("courseState: done, in progress and planned", () => {
  const plan = [
    entry("CS110", "2025FA", "done"),
    entry("CS220", "2026FA", "in_progress"),
    entry("CS310", "2027SP", "planned", "e1"),
  ];
  assert.deepEqual(courseState("CS110", plan), { kind: "done", termId: "2025FA" });
  assert.deepEqual(courseState("CS220", plan), { kind: "in_progress", termId: "2026FA" });
  assert.deepEqual(courseState("CS310", plan), { kind: "planned", termId: "2027SP", entryId: "e1" });
});

test("courseState: the audit wins over the plan, and the latest attempt counts", () => {
  const plan = [
    entry("CS210", "2027SP", "planned", "e1"),       // stale: the audit now shows it
    entry("CS210", "2025SP", "done"),
    entry("CS210", "2026FA", "in_progress"),         // a retake, later
  ];
  assert.deepEqual(courseState("CS210", plan), { kind: "in_progress", termId: "2026FA" });
});

// ---- refusals ----

test("listCodes joins course codes for reading", () => {
  assert.equal(listCodes([]), "");
  assert.equal(listCodes(["CS210"]), "CS 210");
  assert.equal(listCodes(["CS210", "CS240"]), "CS 210 and CS 240");
  assert.equal(listCodes(["CS210", "CS240", "MATH140"]), "CS 210, CS 240 and MATH 140");
});

test("refusalMessage: missing prerequisites", () => {
  assert.equal(refusalMessage({ error: "unmet prerequisites", unmetPrereqs: ["CS240"] }),
               "Plan CS 240 in an earlier term first.");
});

test("refusalMessage: co-requisites may share the term", () => {
  assert.equal(refusalMessage({ error: "unmet prerequisites", unmetPrereqs: ["CS310", "CS341L"] }, ["CS341L"]),
               "Plan CS 310 in an earlier term first. Plan CS 341L in the same term or earlier.");
});

test("refusalMessage: a move that breaks later courses", () => {
  assert.equal(refusalMessage({ error: "planned courses need CS210 earlier", dependentCourses: ["CS310"] }),
               "CS 310 needs this course earlier.");
  assert.equal(refusalMessage({ error: "x", dependentCourses: ["CS310", "CS410"] }),
               "CS 310 and CS 410 need this course earlier.");
});

test("refusalMessage: otherwise the server's text, capitalized", () => {
  assert.equal(refusalMessage({ error: "CS436 is already planned in Fall 2027" }), "CS436 is already planned in Fall 2027");
  assert.equal(refusalMessage({ error: "only terms after Fall 2026 can be planned" }),
               "Only terms after Fall 2026 can be planned");
  assert.equal(refusalMessage({ error: "  " }), "The plan could not be changed.");
});

// ---- removing ----

function course(code: string, prereqs: string[] = [], coreqs: string[] = []): Course {
  return { code, title: code, credits: 3, kind: "CS", area: "", prereqs, coreqs, note: "" };
}
const catalog: Record<string, Course> = Object.fromEntries([
  course("CS210"), course("CS240"), course("CS310", ["CS210", "CS240"]), course("CS410", ["CS310"]),
  course("CS341", [], ["CS341L"]), course("CS341L", [], ["CS341"]), course("MATH141"),
].map((c) => [c.code, c]));

test("dependentsOf: later planned courses that need it", () => {
  const cs210 = entry("CS210", "2027SP", "planned", "e1");
  const plan = [cs210, entry("CS310", "2027FA", "planned", "e2"), entry("MATH141", "2027FA", "planned", "e3")];
  assert.deepEqual(dependentsOf(cs210, plan, catalog).map((e) => e.id), ["e2"]);
});

test("dependentsOf: only direct needs, and not a course already broken in the same term", () => {
  const cs210 = entry("CS210", "2027SP", "planned", "e1");
  const plan = [cs210, entry("CS310", "2027SP", "planned", "e2"),   // same term: CS210 was not in time anyway
                entry("CS410", "2028SP", "planned", "e3")];         // needs CS310, not CS210
  assert.deepEqual(dependentsOf(cs210, plan, catalog), []);
});

test("dependentsOf: a co-requisite in the same term counts", () => {
  const lab = entry("CS341L", "2027SP", "planned", "e1");
  const plan = [lab, entry("CS341", "2027SP", "planned", "e2")];
  assert.deepEqual(dependentsOf(lab, plan, catalog).map((e) => e.id), ["e2"]);
});

test("dependentsOf: nothing lost when the course is also done or in progress in time", () => {
  const cs210 = entry("CS210", "2027SP", "planned", "e1");
  const plan = [entry("CS210", "2026FA", "in_progress"), cs210, entry("CS310", "2027FA", "planned", "e2")];
  assert.deepEqual(dependentsOf(cs210, plan, catalog), []);
});

test("unmetText words prerequisites and co-requisites", () => {
  const broken: PlanEntry = { ...entry("CS341", "2027FA", "planned", "e2"), unmetPrereqs: ["CS310", "CS341L"] };
  assert.equal(unmetText(broken, "Fall 2027", ["CS341L"]), "Needs CS 310 before Fall 2027 · Needs CS 341L by Fall 2027");
  assert.equal(unmetText(entry("CS210", "2027SP", "planned"), "Spring 2027"), "");
});

// ---- moving with the arrow keys ----

test("adjacentTerm: the next plannable term either way, never the current one or earlier", () => {
  const list = terms(["2026SP", "2026FA", "2027SP", "2027FA", "2028SP"], "2026FA");
  assert.equal(adjacentTerm(list, "2027FA", 1)?.id, "2028SP");
  assert.equal(adjacentTerm(list, "2027FA", -1)?.id, "2027SP");
  assert.equal(adjacentTerm(list, "2027SP", -1), null);   // 2026FA is now: not plannable
  assert.equal(adjacentTerm(list, "2028SP", 1), null);    // no later column
});

test("adjacentTerm: from a term without a column, the nearest one either way", () => {
  const list = terms(["2026FA", "2027SP", "2027FA"], "2026FA");
  assert.equal(adjacentTerm(list, "2027SU", 1)?.id, "2027FA");
  assert.equal(adjacentTerm(list, "2027SU", -1)?.id, "2027SP");
});
