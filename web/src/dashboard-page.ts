// Dashboard (DESIGN_HANDOFF.md sections 2, 3, 5): welcome header with stat cards, the plan by term,
// and the Full Degree Requirements card. Data: GET /api/me/dashboard.

import { api, ApiRequestError } from "./api";
import { displayCode } from "./format";
import { drawPlanTree } from "./plan-tree";
import type { Dashboard, RequirementGroup, RequirementItem, Status } from "./types";

function el<K extends keyof HTMLElementTagNameMap>(tag: K, className = "", text = ""): HTMLElementTagNameMap[K] {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text) node.textContent = text;
  return node;
}

// ---------- header + stat cards ----------

function header(d: Dashboard): HTMLElement {
  const s = d.summary;
  const row = el("section", "dash-header");
  const welcome = el("div");
  welcome.append(
    el("h1", "", `Welcome back, ${s.student.firstName}`),
    el("p", "muted", [s.student.program, s.student.standing,
                      s.student.expectedGrad && `Expected graduation ${s.student.expectedGrad}`]
                     .filter(Boolean).join(" · ")),
  );

  const stats = el("div", "stat-row");
  const credits = el("div", "stat-card");
  const track = el("div", "progress-track");
  const fill = el("div", "progress-fill");
  fill.style.width = `${Math.min(100, (s.creditsEarned / s.creditsRequired) * 100)}%`;
  track.append(fill);
  track.setAttribute("role", "progressbar");
  track.setAttribute("aria-valuenow", String(s.creditsEarned));
  track.setAttribute("aria-valuemax", String(s.creditsRequired));
  credits.append(el("div", "stat-label", "Credits earned"),
                 el("div", "stat-value", `${s.creditsEarned} / ${s.creditsRequired}`), track);

  const gpa = el("div", "stat-card");
  gpa.append(el("div", "stat-label", "GPA"),
             el("div", "stat-value is-navy", s.gpa === null ? "—" : s.gpa.toFixed(2)),
             el("div", "stat-check", s.gpa === null ? "No graded courses yet"
                                    : s.gpa >= 2 ? "Good standing" : "Below the 2.0 minimum"));

  const left = el("div", "stat-card");

  left.append(
    el("div", "stat-label", "Not completed"),
    el("div", "stat-value is-navy", String(s.requirementsLeft)),
    el(
      "div",
      "stat-check",
      `${s.inProgressCount} in progress · ${s.needsReviewCount} need review`
    ),
    el(
      "p",
      "muted",
      "The total includes requirements awaiting review."
    )
  );

  stats.append(credits, gpa, left);
  row.append(welcome, stats);
  return row;
}

// ---------- plan tree ----------

function planTree(d: Dashboard): HTMLElement {
  const card = el("section", "card plan-card");
  const scroller = el("div", "plan-scroll");
  card.append(scroller);
  // Columns share the card's width; redraw when it changes (narrow screens scroll sideways instead).
  let lastWidth = -1;
  const draw = () => {
    const width = scroller.clientWidth;
    if (width === lastWidth || width === 0) return;
    lastWidth = width;
    scroller.replaceChildren(drawPlanTree(d, width));
  };
  new ResizeObserver(draw).observe(scroller);
  return card;
}

// ---------- full degree requirements ----------

type Tab =
  | "all"
  | "remaining"
  | "in_progress"
  | "done"
  | "needs_review";

const TABS: { id: Tab; label: string }[] = [
  { id: "all", label: "All" },
  { id: "remaining", label: "Remaining" },
  { id: "in_progress", label: "In progress" },
  { id: "done", label: "Completed" },
  { id: "needs_review", label: "Needs review" },
];

function inTab(item: RequirementItem, tab: Tab): boolean {
  const needsReview = item.reviewReasons.length > 0;

  if (tab === "all") {
    return true;
  }

  if (tab === "needs_review") {
    return needsReview;
  }

  // Items needing review appear in All and Needs review only.
  if (needsReview) {
    return false;
  }

  if (tab === "remaining") {
    return item.status === "remaining" || item.status === "planned";
  }

  return item.status === tab;
}

function statusIcon(status: Status): HTMLElement {
  const icon = el("span", `req-icon is-${status}`, status === "done" ? "✓" : "");
  icon.setAttribute("role", "img");
  icon.setAttribute("aria-label", { done: "Completed", in_progress: "In progress", planned: "Planned", remaining: "Remaining" }[status]);
  return icon;
}

function requirementRow(item: RequirementItem): HTMLElement {
  const row = el("li", "req-row");
  const content = el("div", "req-title");
  const needsReview = item.reviewReasons.length > 0;

  content.append(el("span", "", item.title || "?"));

  if (item.explanation) {
    content.append(el("p", "muted", item.explanation));
  }

  if (item.evidenceCourseCodes.length > 0) {
    const courses = item.evidenceCourseCodes
      .map((code) => displayCode(code))
      .join(", ");

    content.append(el("p", "muted", `Evidence: ${courses}`));
  }

  if (needsReview) {
    content.append(el("strong", "", "Needs review"));

    const reasons = el("ul", "muted");
    for (const reason of item.reviewReasons) {
      reasons.append(el("li", "", reason));
    }
    content.append(reasons);
  }

  const redundantWaiverNote =
    item.code === "FYS"
    && item.status === "done"
    && item.note === "Waived: past the first year"
    && item.explanation.length > 0;

  if (item.note && !redundantWaiverNote) {
    content.append(el("p", "muted", item.note));
  }

  const icon = needsReview
    ? el("span", "req-icon", "?")
    : statusIcon(item.status);

  if (needsReview) {
    icon.setAttribute("role", "img");
    icon.setAttribute("aria-label", "Needs review");
  }

  row.append(
    icon,
    el("span", "req-code", displayCode(item.code)),
    content,
    el(
      "span",
      "req-credits",
      item.credits === null ? "" : String(item.credits)
    )
  );

  return row;
}

function requirementColumn(g: RequirementGroup, tab: Tab): HTMLElement {
  const col = el("div", `req-col band-${g.id}`);
  const head = el("div", "req-head");
  head.append(el("h3", "", g.name), el("span", "muted", `${g.done} / ${g.total}`));
  const track = el("div", "progress-track");
  const fill = el("div", "progress-fill");
  fill.style.width = `${g.total ? (g.done / g.total) * 100 : 0}%`;
  track.append(fill);
  const list = el("ul", "req-list");
  for (const item of g.items) {
    if (inTab(item, tab)) {
      list.append(requirementRow(item));
    }
  }
  if (!list.children.length) list.append(el("li", "muted", "Nothing here"));
  col.append(head, track, list);
  return col;
}

function requirementsCard(d: Dashboard): HTMLElement {
  const card = el("section", "card req-card");
  const head = el("div", "req-card-head");
  const titles = el("div");
  titles.append(el("h2", "", "Full Degree Requirements"),
                el("p", "muted", `${d.summary.student.program} · ${d.version.label} · ${d.summary.creditsRequired} credits required`));
  const tabs = el("div", "tabs");
  tabs.setAttribute("role", "group");
  tabs.setAttribute("aria-label", "Filter requirements");
  const columns = el("div", "req-columns");

  let tab: Tab = "all";
  const buttons = TABS.map(({ id, label }) => {
    const b = el("button", "tab", label);
    b.type = "button";
    b.addEventListener("click", () => { tab = id; draw(); });
    tabs.append(b);
    return b;
  });
  function draw(): void {
    buttons.forEach((b, i) => b.setAttribute("aria-pressed", String(TABS[i].id === tab)));
    columns.replaceChildren(...d.requirements.map((g) => requirementColumn(g, tab)));
  }
  draw();

  head.append(titles, tabs);
  card.append(head, columns);
  return card;
}

// ---------- page ----------

export function renderDashboardPage(container: HTMLElement): void {
  container.replaceChildren(el("p", "muted", "Loading…"));
  api.dashboard()
    .then((d) => {
      const parts: HTMLElement[] = [header(d), planTree(d), requirementsCard(d)];
      if (d.warnings.length) {
        const notes = el("details", "card dash-notes");
        notes.append(el("summary", "", `Assumptions behind these numbers (${d.warnings.length})`));
        const list = el("ul");
        for (const w of d.warnings) list.append(el("li", "", w));
        notes.append(list);
        parts.push(notes);
      }
      container.replaceChildren(...parts);
    })
    .catch((err: unknown) => {
      if (err instanceof ApiRequestError && err.status === 404) {
        const empty = el("section", "card dash-empty");
        const link = el("a", "btn-primary", "Upload your degree audit");
        link.href = "#/audit";
        empty.append(el("h2", "", "Welcome"),
                     el("p", "muted", "Your dashboard is built from your degree audit. Upload it once to see your progress."),
                     link);
        container.replaceChildren(empty);
      } else {
        container.replaceChildren(el("p", "error",
          err instanceof ApiRequestError ? err.message : "Cannot reach the advisor server. Is it running on port 8080?"));
      }
    });
}
