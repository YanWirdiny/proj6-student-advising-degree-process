// What the planner needs to know about the student's plan, as pure functions: no fetching, no DOM,
// so they run under `node --test` (src/plan-model.test.ts). The server decides; these only choose
// what to offer and how to word its answers. Imports carry ".ts" for the test runner.

import { displayCode } from "./format.ts";
import type { ApiError, Course, PlanEntry, Term } from "./types.ts";

// ---- terms ----

const SEASONS = ["WI", "SP", "SU", "FA"];   // calendar order, as termOrder in src/catalog/terms.cpp

// Sortable number for a term id: "2027SP" < "2027FA" < "2028SP". -1 when malformed.
export function termOrder(termId: string): number {
  const m = /^(\d{4})(WI|SP|SU|FA)$/.exec(termId);
  return m ? Number(m[1]) * 4 + SEASONS.indexOf(m[2]) : -1;
}

// Term in session on a date, the server's rule (termForDate): Jan WI, Feb-May SP, Jun-Aug SU, Sep-Dec FA.
export function termForDate(date: Date): string {
  const month = date.getMonth() + 1;
  const season = month === 1 ? "WI" : month <= 5 ? "SP" : month <= 8 ? "SU" : "FA";
  return `${date.getFullYear()}${season}`;
}

// "2027SP" -> its label from the dashboard's terms ("Spring 2027"); the id itself when unknown.
export function termLabel(terms: Term[], id: string): string {
  return terms.find((t) => t.id === id)?.label ?? id;
}

// Terms a course can be planned into: those after the current term, in order. The current term is
// the one marked isCurrent; a winter or summer session without courses has no column, so then
// today's date decides.
export function plannableTerms(terms: Term[], today: Date = new Date()): Term[] {
  const current = terms.find((t) => t.isCurrent)?.id ?? termForDate(today);
  const after = termOrder(current);
  return terms.filter((t) => termOrder(t.id) > after);
}

// The plannable term next to `termId`: the first one after it (step 1) or the last one before it
// (step -1). null when there is none. Used by the arrow keys on a planned course.
export function adjacentTerm(terms: Term[], termId: string, step: 1 | -1, today: Date = new Date()): Term | null {
  const at = termOrder(termId);
  const options = plannableTerms(terms, today);
  if (step === 1) return options.find((t) => termOrder(t.id) > at) ?? null;
  const before = options.filter((t) => termOrder(t.id) < at);
  return before[before.length - 1] ?? null;
}

// ---- one course in the plan ----

export type CourseState =
  | { kind: "free" }                                     // can be added
  | { kind: "done" | "in_progress"; termId: string }     // from the audit
  | { kind: "planned"; termId: string; entryId: string };

// Where `code` stands for this student. The audit wins over the plan; among several attempts the
// latest counts. Failed and withdrawn attempts are not in the dashboard plan, so they read "free".
export function courseState(code: string, plan: PlanEntry[]): CourseState {
  let best: PlanEntry | undefined;
  const rank = (e: PlanEntry) => (e.status === "planned" ? 0 : 1);
  for (const e of plan) {
    if (e.courseCode !== code) continue;
    if (!best || rank(e) > rank(best) || (rank(e) === rank(best) && termOrder(e.termId) > termOrder(best.termId)))
      best = e;
  }
  if (!best) return { kind: "free" };
  if (best.status === "planned") return { kind: "planned", termId: best.termId, entryId: best.id };
  return { kind: best.status, termId: best.termId };
}

// ---- the server's refusals, for people ----

// "CS 210" / "CS 210 and CS 240" / "CS 210, CS 240 and MATH 140"
export function listCodes(codes: string[]): string {
  const shown = codes.map(displayCode);
  return shown.length <= 1 ? (shown[0] ?? "") : `${shown.slice(0, -1).join(", ")} and ${shown[shown.length - 1]}`;
}

// One line to show next to the course. Uses the extra keys when present, the server's text otherwise.
// `coreqs`: the course's co-requisites (Course.coreqs). The server lists missing prerequisites and
// co-requisites together in unmetPrereqs; a co-requisite may share the term, so it is worded apart.
export function refusalMessage(body: ApiError, coreqs: string[] = []): string {
  if (body.unmetPrereqs?.length) {
    const pre = body.unmetPrereqs.filter((c) => !coreqs.includes(c));
    const co = body.unmetPrereqs.filter((c) => coreqs.includes(c));
    const parts: string[] = [];
    if (pre.length) parts.push(`Plan ${listCodes(pre)} in an earlier term first.`);
    if (co.length) parts.push(`Plan ${listCodes(co)} in the same term or earlier.`);
    return parts.join(" ");
  }
  if (body.dependentCourses?.length)
    return `${listCodes(body.dependentCourses)} ${body.dependentCourses.length === 1 ? "needs" : "need"} this course earlier.`;
  const text = body.error.trim();
  return text ? text[0].toUpperCase() + text.slice(1) : "The plan could not be changed.";
}

// ---- removing a planned course ----

// Planned courses that would lose `entry` if it were removed: those with it as a prerequisite in
// a later term, or as a co-requisite in the same or a later term, unless another attempt of the
// course (done, in progress or planned) still comes in time. Used to ask before removing.
export function dependentsOf(entry: PlanEntry, plan: PlanEntry[], courses: Record<string, Course>): PlanEntry[] {
  const code = entry.courseCode;
  const at = termOrder(entry.termId);
  return plan.filter((e) => {
    if (e.status !== "planned" || e.id === entry.id) return false;
    const course = courses[e.courseCode];
    if (!course) return false;
    const target = termOrder(e.termId);
    const asPrereq = course.prereqs.includes(code) && target > at;
    const asCoreq = course.coreqs.includes(code) && target >= at;
    if (!asPrereq && !asCoreq) return false;
    const stillThere = plan.some((o) => o.id !== entry.id && o.courseCode === code &&
      (asPrereq ? termOrder(o.termId) < target : termOrder(o.termId) <= target));
    return !stillThere;
  });
}

// Tooltip for a planned course whose prerequisites are missing (PlanEntry.unmetPrereqs):
// "Needs CS 210 before Fall 2027" / "Needs CS 341L by Fall 2027". "" when nothing is missing.
export function unmetText(entry: PlanEntry, termLabel: string, coreqs: string[] = []): string {
  const pre = entry.unmetPrereqs.filter((c) => !coreqs.includes(c));
  const co = entry.unmetPrereqs.filter((c) => coreqs.includes(c));
  const parts: string[] = [];
  if (pre.length) parts.push(`Needs ${listCodes(pre)} before ${termLabel}`);
  if (co.length) parts.push(`Needs ${listCodes(co)} by ${termLabel}`);
  return parts.join(" · ");
}
