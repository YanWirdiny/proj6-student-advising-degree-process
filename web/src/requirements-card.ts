// Full Degree Requirements card on the Dashboard (DESIGN_HANDOFF.md section 5): one column per
// requirement group, filtered by status tabs (requirement-filter.ts decides which items a tab shows).

import { el } from "./dom";
import { displayCode } from "./format";
import { matchesRequirementTab, type RequirementTab } from "./requirement-filter";
import type { Dashboard, RequirementGroup, RequirementItem, Status } from "./types";

// The selected tab. Owned by the page (dashboard-page.ts), so it survives the redraw that follows
// every plan change; clicking a tab updates it.
export interface RequirementsView { tab: RequirementTab }

const TABS: { id: RequirementTab; label: string }[] = [
  { id: "all", label: "All" },
  { id: "remaining", label: "Remaining" },
  { id: "in_progress", label: "In progress" },
  { id: "done", label: "Completed" },
  { id: "needs_review", label: "Needs review" },
];

const STATUS_NAME: Record<Status, string> = {
  done: "Completed", in_progress: "In progress", planned: "Planned", remaining: "Remaining",
};

export function requirementsCard(d: Dashboard, view: RequirementsView): HTMLElement {
  const titles = el("div");
  titles.append(el("h2", "", "Full Degree Requirements"),
                el("p", "muted", `${d.summary.student.program} · ${d.version.label} · ` +
                                 `${d.summary.creditsRequired} credits required`));
  const tabs = el("div", "tabs");
  tabs.setAttribute("role", "group");
  tabs.setAttribute("aria-label", "Filter requirements");
  const columns = el("div", "req-columns");

  const buttons = TABS.map(({ id, label }) => {
    const b = el("button", "tab", label);
    b.type = "button";
    b.addEventListener("click", () => { view.tab = id; draw(); });
    tabs.append(b);
    return b;
  });
  function draw(): void {
    buttons.forEach((b, i) => b.setAttribute("aria-pressed", String(TABS[i].id === view.tab)));
    columns.replaceChildren(...d.requirements.map((g) => requirementColumn(g, view.tab)));
  }
  draw();

  const head = el("div", "req-card-head");
  head.append(titles, tabs);
  const card = el("section", "card req-card");
  card.append(head, columns);
  return card;
}

function requirementColumn(g: RequirementGroup, tab: RequirementTab): HTMLElement {
  const head = el("div", "req-head");
  head.append(el("h3", "", g.name), el("span", "muted", `${g.done} / ${g.total}`));
  const track = el("div", "progress-track");
  const fill = el("div", "progress-fill");
  fill.style.width = `${g.total ? (g.done / g.total) * 100 : 0}%`;
  track.append(fill);
  const list = el("ul", "req-list");
  for (const item of g.items)
    if (matchesRequirementTab(item, tab)) list.append(requirementRow(item));
  if (!list.children.length) list.append(el("li", "muted", "Nothing here"));
  const col = el("div", `req-col band-${g.id}`);
  col.append(head, track, list);
  return col;
}

// One requirement: status icon (or "?" when it needs review), code, title with explanation,
// evidence, review reasons and note, and credits.
function requirementRow(item: RequirementItem): HTMLElement {
  const needsReview = item.reviewReasons.length > 0;
  const content = el("div", "req-title");
  content.append(el("span", "", item.title || "?"));
  if (item.explanation) content.append(el("p", "muted", item.explanation));
  if (item.evidenceCourseCodes.length > 0)
    content.append(el("p", "muted", `Evidence: ${item.evidenceCourseCodes.map(displayCode).join(", ")}`));
  if (needsReview) {
    const reasons = el("ul", "muted");
    for (const reason of item.reviewReasons) reasons.append(el("li", "", reason));
    content.append(el("strong", "", "Needs review"), reasons);
  }
  // The FYS waiver note repeats what its explanation already says.
  const redundantWaiverNote = item.code === "FYS" && item.status === "done"
    && item.note === "Waived: past the first year" && item.explanation.length > 0;
  if (item.note && !redundantWaiverNote) content.append(el("p", "muted", item.note));

  const row = el("li", "req-row");
  row.append(needsReview ? icon("req-icon", "?", "Needs review")
                         : icon(`req-icon is-${item.status}`, item.status === "done" ? "✓" : "", STATUS_NAME[item.status]),
             el("span", "req-code", displayCode(item.code)),
             content,
             el("span", "req-credits", item.credits === null ? "" : String(item.credits)));
  return row;
}

function icon(className: string, text: string, label: string): HTMLElement {
  const span = el("span", className, text);
  span.setAttribute("role", "img");
  span.setAttribute("aria-label", label);
  return span;
}
