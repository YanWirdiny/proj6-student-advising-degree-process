// The plan card on the Dashboard (DESIGN_HANDOFF.md section 3): the plan tree, and above it what
// the student needs while changing the plan: the question before removing a course another
// planned course needs, and the result of the last change.

import { el } from "./dom";
import { displayCode } from "./format";
import { termLabel } from "./plan-model";
import { drawPlanTree } from "./plan-tree";
import type { Dashboard, PlanEntry } from "./types";

// State and actions of the card. Owned by the page (dashboard-page.ts), so it survives the
// redraw that follows every plan change.
export interface PlanCardUi {
  // A failure is shown; a success is for screen readers only (the tree itself shows the result).
  notice: { text: string; isError: boolean } | null;
  confirming: { entry: PlanEntry; dependents: PlanEntry[] } | null;
  onRemove: (entry: PlanEntry) => void;                 // ✕ or Delete on a planned course
  onMove: (entry: PlanEntry, termId: string) => void;   // dropped on a term, or ← / →
  onConfirm: () => void;
  onCancel: () => void;
}

// `scrollLeft`: where the tree was scrolled before the redraw, so a change keeps the view.
export function planCard(d: Dashboard, ui: PlanCardUi, scrollLeft = 0): HTMLElement {
  const card = el("section", "card plan-card");
  if (ui.notice) card.append(noticeLine(ui.notice));
  const bar = confirmBar(d, ui);
  if (bar) card.append(bar);

  // An audit whose only courses were failed or withdrawn leaves nothing to draw (they are not on
  // the tree), and neither does a new student before planning: say what to do instead.
  if (d.plan.length === 0) {
    card.append(el("p", "plan-empty",
      "No courses on your plan yet. Search for a course above and press + Add to plan it in a future term."));
    return card;
  }

  // Columns share the card's width; redraw when it changes (narrow screens scroll sideways instead).
  const scroller = el("div", "plan-scroll");
  card.append(scroller);
  let lastWidth = -1;
  new ResizeObserver(() => {
    const width = scroller.clientWidth;
    if (width === lastWidth || width === 0) return;
    lastWidth = width;
    const first = scroller.childElementCount === 0;
    scroller.replaceChildren(drawPlanTree(d, width, { onRemove: ui.onRemove, onMove: ui.onMove }));
    if (first) scroller.scrollLeft = scrollLeft;
  }).observe(scroller);
  return card;
}

function noticeLine(notice: { text: string; isError: boolean }): HTMLElement {
  const line = el("p", notice.isError ? "plan-notice is-error" : "plan-notice sr-only", notice.text);
  line.setAttribute("role", "status");
  line.tabIndex = -1;   // the page moves focus here when the focused course disappeared
  return line;
}

// "CS 310 (Fall 2027) needs CS 210. Remove it from Spring 2027 anyway?" with Remove / Cancel.
// Inline, never alert().
function confirmBar(d: Dashboard, ui: PlanCardUi): HTMLElement | null {
  if (!ui.confirming) return null;
  const { entry, dependents } = ui.confirming;
  const course = displayCode(entry.courseCode);
  const who = dependents.map((e) => `${displayCode(e.courseCode)} (${termLabel(d.terms, e.termId)})`).join(", ");

  const bar = el("div", "plan-confirm");
  bar.setAttribute("role", "alertdialog");
  bar.setAttribute("aria-label", `Remove ${course}?`);
  bar.append(el("p", "", `${who} ${dependents.length === 1 ? "needs" : "need"} ${course}. ` +
                         `Remove it from ${termLabel(d.terms, entry.termId)} anyway?`));
  const remove = el("button", "btn-danger", "Remove");
  remove.type = "button";
  remove.addEventListener("click", ui.onConfirm);
  const cancel = el("button", "btn-secondary", "Cancel");
  cancel.type = "button";
  cancel.addEventListener("click", ui.onCancel);
  bar.addEventListener("keydown", (e) => { if (e.key === "Escape") ui.onCancel(); });
  bar.append(remove, cancel);
  return bar;
}
