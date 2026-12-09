// Dashboard (DESIGN_HANDOFF.md sections 2, 3, 5): the page that puts together the header with stat
// cards (dashboard-header.ts), the plan card (plan-card.ts) and the Full Degree Requirements card
// (requirements-card.ts), and runs the plan changes made in the tree (removing, moving).
//
// Data comes from the shared plan (plan-state.ts), so a course added from the navbar search shows
// here at once. The page redraws on every change while it is on screen, and stops listening once
// another page has replaced it.

import { ApiRequestError } from "./api";
import { dashboardHeader } from "./dashboard-header";
import { el } from "./dom";
import { displayCode } from "./format";
import { planCard, type PlanCardUi } from "./plan-card";
import { dependentsOf, termLabel } from "./plan-model";
import { planState, UNREACHABLE, type PlanData } from "./plan-state";
import { requirementsCard, type RequirementsView } from "./requirements-card";
import type { Dashboard, PlanEntry } from "./types";

export function renderDashboardPage(container: HTMLElement): void {
  const page = el("div", "dash-page");
  page.append(el("p", "muted", "Loading…"));
  container.replaceChildren(page);

  // What survives a redraw: the requirements tab, the plan card's question and last result, and
  // (read from the old tree just before) the tree's sideways scroll.
  const view: RequirementsView = { tab: "all" };
  let shown = false;
  const show = (d: PlanData) => {
    const scroll = page.querySelector<HTMLElement>(".plan-scroll")?.scrollLeft ?? 0;
    page.replaceChildren(...(d === null ? [noAudit()] : pageParts(d, ui, view, scroll)));
    shown = true;
  };
  const redraw = () => show(planState.current() ?? null);

  // ---- removing a planned course: allowed even when a later course needs it, but then ask
  //      first; the courses that lose a prerequisite show a warning afterwards ----
  async function remove(entry: PlanEntry): Promise<void> {
    const course = displayCode(entry.courseCode);
    const term = termLabel(planState.current()?.terms ?? [], entry.termId);
    ui.confirming = null;
    ui.notice = null;
    redraw();
    const result = await planState.removeEntry(entry.id);   // on success the plan was refreshed
    if (!page.isConnected) return;
    if (result.ok) {
      const broken = (planState.current()?.plan ?? []).filter((e) => e.unmetPrereqs.includes(entry.courseCode)).length;
      ui.notice = {
        text: `Removed ${course} from ${term}.` + (broken
          ? ` ${broken} planned course${broken === 1 ? " is" : "s are"} now missing a prerequisite (marked ⚠).`
          : ""),
        isError: false,
      };
    } else {
      ui.notice = { text: result.message, isError: true };
    }
    redraw();
    page.querySelector<HTMLElement>(".plan-notice")?.focus();   // the course that had focus is gone
  }

  // ---- moving a planned course (drag and drop, or ← / →); the server checks the new term ----
  async function move(entry: PlanEntry, termId: string): Promise<void> {
    const d = planState.current();
    const course = displayCode(entry.courseCode);
    const term = termLabel(d?.terms ?? [], termId);
    ui.confirming = null;
    ui.notice = null;
    const result = await planState.moveEntry(entry.id, termId, d?.courses[entry.courseCode]?.coreqs ?? []);
    if (!page.isConnected) return;
    ui.notice = result.ok
      ? { text: `Moved ${course} to ${term}.`, isError: false }   // read aloud only
      : { text: `${course} was not moved to ${term}. ${result.message}`, isError: true };
    redraw();   // on a refusal this also puts a dragged course back
    // Keep focus on the course, so ← / → can be pressed again.
    page.querySelector<SVGGElement>(`.tree-node[data-entry="${CSS.escape(entry.id)}"]`)?.focus();
  }

  const ui: PlanCardUi = {
    notice: null,
    confirming: null,
    onMove: (entry, termId) => { void move(entry, termId); },
    onRemove: (entry) => {
      const d = planState.current();
      if (!d) return;
      const dependents = dependentsOf(entry, d.plan, d.courses);
      if (!dependents.length) { void remove(entry); return; }
      ui.confirming = { entry, dependents };
      ui.notice = null;
      redraw();
      page.querySelector<HTMLElement>(".plan-confirm .btn-secondary")?.focus();   // Cancel: the safe choice
    },
    onConfirm: () => { if (ui.confirming) void remove(ui.confirming.entry); },
    onCancel: () => { ui.confirming = null; redraw(); },
  };

  const stop = planState.subscribe((d) => {
    if (!page.isConnected) { stop(); return; }   // the student went to another page
    show(d);
  });
  planState.load()
    .then((d) => { if (page.isConnected && !shown) show(d); })   // cached: no listener call came
    .catch((err: unknown) => {
      page.replaceChildren(el("p", "error", err instanceof ApiRequestError ? err.message : UNREACHABLE));
    });
}

function pageParts(d: Dashboard, ui: PlanCardUi, view: RequirementsView, treeScroll: number): HTMLElement[] {
  const parts = [dashboardHeader(d), planCard(d, ui, treeScroll), requirementsCard(d, view)];
  if (d.warnings.length) parts.push(assumptions(d.warnings));
  return parts;
}

// No audit uploaded yet: point to the upload.
function noAudit(): HTMLElement {
  const link = el("a", "btn-primary", "Upload your degree audit");
  link.href = "#/audit";
  const card = el("section", "card dash-empty");
  card.append(el("h2", "", "Welcome"),
              el("p", "muted", "Your dashboard is built from your degree audit. Upload it once to see your progress."),
              link);
  return card;
}

// The assumptions the server made (dashboard warnings), folded away under the cards.
function assumptions(warnings: string[]): HTMLElement {
  const list = el("ul");
  for (const w of warnings) list.append(el("li", "", w));
  const notes = el("details", "card dash-notes");
  notes.append(el("summary", "", `Assumptions behind these numbers (${warnings.length})`), list);
  return notes;
}
