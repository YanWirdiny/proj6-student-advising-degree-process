// One course in the navbar search results: its code and details, what it is to this student
// (Completed, In progress, ✓ Planned) or "+ Add" with a term picker, and a line for the server's
// answer. The state comes from the shared plan (plan-state.ts), so it stays right after a change
// made here or on the Dashboard: the search calls `update` on every plan change.

import { el } from "./dom";
import { displayCode } from "./format";
import { courseState, plannableTerms, termLabel, type CourseState } from "./plan-model";
import { planState, UNREACHABLE, type PlanData } from "./plan-state";
import type { Course, Term } from "./types";

export function resultRow(course: Course): { row: HTMLLIElement; update: () => void } {
  const text = el("div", "search-row-text");
  text.append(el("span", "search-row-code", displayCode(course.code)), el("span", "search-row-meta", metaLine(course)));
  let action: HTMLElement = el("span");     // right side: replaced by update()
  let picker: HTMLElement | null = null;    // the term buttons, while open
  const message = el("p", "search-row-message");
  message.setAttribute("role", "status");
  message.tabIndex = -1;
  const row = el("li", "search-row");
  row.append(text, action, message);

  function say(textContent: string, isError = false): void {
    message.textContent = textContent;
    message.classList.toggle("is-error", isError);
  }

  function closePicker(): void {
    picker?.remove();
    picker = null;
    action.setAttribute("aria-expanded", "false");
  }

  function openPicker(terms: Term[]): void {
    picker = el("div", "search-terms");
    picker.setAttribute("role", "group");
    picker.setAttribute("aria-label", `Choose a term for ${displayCode(course.code)}`);
    picker.append(el("span", "search-terms-label", "Add to"));
    const buttons = terms.map((term) => {
      const b = el("button", "search-term", term.label);
      b.type = "button";
      b.addEventListener("click", () => { void add(term, buttons); });
      return b;
    });
    picker.append(...buttons);
    row.insertBefore(picker, message);
    action.setAttribute("aria-expanded", "true");
    buttons[0]?.focus();
  }

  async function add(term: Term, buttons: HTMLButtonElement[]): Promise<void> {
    buttons.forEach((b) => { b.disabled = true; });
    say(`Adding to ${term.label}…`);
    const result = await planState.addCourse(course, term.id);
    if (result.ok) {
      closePicker();
      update();                         // the shared plan was refreshed: shows "✓ Planned"
      say(`Added to ${term.label}.`);
      message.focus();                  // the button that had focus is gone
    } else {
      buttons.forEach((b) => { b.disabled = false; });
      say(result.message, true);
    }
  }

  // The right side for the current plan.
  function actionFor(data: PlanData | undefined, state: CourseState | null): HTMLElement {
    if (data === undefined) return disabledAdd(UNREACHABLE);
    if (data === null || !state) return disabledAdd("Upload your degree audit first");
    switch (state.kind) {
      case "done":        return el("span", "search-state is-done", "Completed");
      case "in_progress": return el("span", "search-state is-progress", "In progress");
      case "planned":     return el("span", "search-state is-planned", `✓ Planned · ${termLabel(data.terms, state.termId)}`);
    }
    const terms = plannableTerms(data.terms);
    if (!terms.length) return disabledAdd("No future term to plan into");
    const button = el("button", "search-add", "+ Add");
    button.type = "button";
    button.setAttribute("aria-expanded", picker ? "true" : "false");
    button.addEventListener("click", () => {
      if (picker) closePicker();
      else { say(""); openPicker(terms); }
    });
    return button;
  }

  function update(): void {
    const data = planState.current();
    const state = data ? courseState(course.code, data.plan) : null;
    if (!state || state.kind !== "free") closePicker();
    const next = actionFor(data, state);
    action.replaceWith(next);
    action = next;
  }

  update();
  return { row, update };
}

// "Data Structures · 4 cr · CS"
function metaLine(course: Course): string {
  const credits = course.credits === null ? "— cr" : `${course.credits} cr`;
  return [course.title || "Title not available", credits, kindLabel(course)].join(" · ");
}

function kindLabel(course: Course): string {
  if (course.kind === "CS") return "CS";
  if (course.kind === "GEN_ED") return "Gen Ed";
  return course.area ? `Distribution · ${course.area}` : "Distribution";
}

// "+ Add" that cannot be used now; the reason shows on hover and is read aloud.
function disabledAdd(reason: string): HTMLButtonElement {
  const add = el("button", "search-add", "+ Add");
  add.type = "button";
  add.disabled = true;
  add.title = reason;
  add.setAttribute("aria-label", `+ Add (${reason})`);
  return add;
}
