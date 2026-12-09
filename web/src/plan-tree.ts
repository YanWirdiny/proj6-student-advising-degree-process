// Draws the plan tree (DESIGN_HANDOFF.md section 3) as SVG from layoutTree's coordinates.
// Layout logic lives in layout-tree.ts (unit-tested); this file only paints. What the student can
// do to a planned course (drag, ← →, ✕) is in tree-interactions.ts.

import { svg } from "./dom";
import { displayCode } from "./format";
import { layoutTree, SIZES, type Band, type TreeLayout, type TreeNode } from "./layout-tree";
import { plannableTerms, termLabel, unmetText } from "./plan-model";
import { addArrowKeys, addDrag, addRemove } from "./tree-interactions";
import type { Dashboard, PlanEntry, Term } from "./types";

export interface TreeOptions {
  // Called when the student asks to remove a planned course (its ✕, or Delete on the focused
  // node). The page decides whether to ask first; the tree never calls the server.
  onRemove?: (entry: PlanEntry) => void;
  // Called when a planned course is dropped on another plannable term, or moved with ← / →.
  // The server checks the move; the page redraws (or shows the refusal).
  onMove?: (entry: PlanEntry, termId: string) => void;
}

const BAND_FILL: Record<Band, { color: string; opacity: number }> = {
  cs:           { color: "var(--umb-beacon-blue)", opacity: 0.07 },
  math_science: { color: "var(--umb-light-blue)",  opacity: 0.16 },
  gen_ed:       { color: "var(--umb-navy)",        opacity: 0.04 },
};

const STATUS_TEXT = { done: "completed", in_progress: "in progress", planned: "planned" } as const;

export function drawPlanTree(d: Dashboard, availableWidth: number, options: TreeOptions = {}): SVGSVGElement {
  const columnWidth = Math.max(156, (availableWidth - SIZES.sidePad * 2) / Math.max(1, d.terms.length));
  const layout = layoutTree(d.terms, d.plan, d.courses, columnWidth);
  const root = svg("svg", {
    width: layout.width, height: layout.height, viewBox: `0 0 ${layout.width} ${layout.height}`,
    class: "plan-tree", role: "group", "aria-label": "Courses by term, with prerequisite links",
  });

  // Back to front: bands, drop zones, header, edges, courses.
  drawBands(root, layout);
  const plannable = new Set(plannableTerms(d.terms).map((t) => t.id));
  const zones = drawDropZones(root, layout, plannable);
  root.append(header(layout, d.terms));
  for (const e of layout.edges)
    root.append(svg("path", { d: e.path, class: e.dashed ? "tree-edge is-dashed" : "tree-edge" }));

  const entries = new Map(d.plan.map((e) => [e.id, e]));
  for (const n of layout.nodes) {
    const entry = entries.get(n.entryId);
    const g = drawNode(d, n, entry, options);
    // Planned courses can be removed and moved; courses from the audit cannot.
    if (entry && n.status === "planned") {
      if (options.onRemove) addRemove(g, n.width, entry, termLabel(d.terms, n.termId), options.onRemove);
      const onMove = options.onMove;
      if (onMove) {
        const move = (termId: string) => onMove(entry, termId);
        addDrag(root, g, n, layout, zones, plannable, move);
        addArrowKeys(g, d.terms, n.termId, move);
      }
    }
    root.append(g);
  }
  return root;
}

// One course: a rounded box with code and title, a tooltip, and a warning when a planned course
// lost a prerequisite (red outline, ⚠, the reason in the tooltip).
function drawNode(d: Dashboard, n: TreeNode, entry: PlanEntry | undefined, options: TreeOptions): SVGGElement {
  const course = d.courses[n.code];
  const title = course?.title ?? "";
  const planned = !!entry && n.status === "planned";
  const warning = planned ? unmetText(entry, termLabel(d.terms, n.termId), course?.coreqs) : "";
  const movable = planned && !!options.onMove;

  const classes = ["tree-node", `is-${n.status}`];
  if (warning) classes.push("is-warning");
  if (movable) classes.push("is-draggable");
  const g = svg("g", { class: classes.join(" "), transform: `translate(${n.x} ${n.y})`, tabindex: 0,
                       "data-entry": n.entryId });
  g.append(svg("title", {}, `${displayCode(n.code)} ${title}`.trim() + ` · ${STATUS_TEXT[n.status]}` +
                            (warning ? ` · ⚠ ${warning}` : "") +
                            (movable ? " · drag to another term, or use ← →" : "")));
  g.append(svg("rect", { width: n.width, height: n.height, rx: SIZES.nodeHeight / 2 }));
  const code = svg("text", { x: n.width / 2, y: 20, class: "tree-node-code", "text-anchor": "middle" });
  if (warning) code.append(svg("tspan", { class: "tree-warn" }, "⚠ "));
  code.append(displayCode(n.code));
  g.append(code, svg("text", { x: n.width / 2, y: 34, class: "tree-node-title", "text-anchor": "middle" },
                     truncate(title, 24)));
  return g;
}

function drawBands(root: SVGSVGElement, layout: TreeLayout): void {
  for (const b of layout.bands) {
    const fill = BAND_FILL[b.id];
    root.append(svg("rect", { x: SIZES.sidePad / 2, y: b.y, width: layout.width - SIZES.sidePad, height: b.height,
                              rx: 12, fill: fill.color, "fill-opacity": fill.opacity }));
    root.append(svg("text", { x: SIZES.sidePad, y: b.y + 16, class: "tree-band-label" }, b.label));
  }
}

// One per term column, shown only while a course is dragged (CSS .is-dragging): open where a
// course may go, blocked for the current term and earlier.
function drawDropZones(root: SVGSVGElement, layout: TreeLayout, plannable: Set<string>): SVGRectElement[] {
  return layout.columns.map((c) => {
    const zone = svg("rect", { x: c.x, y: 4, width: c.width, height: layout.height - 8, rx: 8,
                               class: plannable.has(c.termId) ? "tree-drop is-open" : "tree-drop is-blocked" });
    root.append(zone);
    return zone;
  });
}

// Year label centred over its terms ("Year 1 · 2023–24"), term label per column, NOW pill, and a
// divider before each column (thicker where a new academic year starts).
function header(layout: TreeLayout, terms: Term[]): SVGGElement {
  const g = svg("g");
  for (let i = 0; i < terms.length; ) {
    let j = i;
    while (j + 1 < terms.length && terms[j + 1].year === terms[i].year) j++;
    const x = (layout.columns[i].x + layout.columns[j].x + layout.columns[j].width) / 2;
    g.append(svg("text", { x, y: 18, class: "tree-year", "text-anchor": "middle" },
                 `Year ${terms[i].year} · ${terms[i].academicYear}`));
    i = j + 1;
  }
  terms.forEach((t, i) => {
    const c = layout.columns[i];
    const cx = c.x + c.width / 2;
    g.append(svg("text", { x: cx, y: 36, class: "tree-term", "text-anchor": "middle" }, t.label));
    if (t.isCurrent) {
      g.append(svg("rect", { x: cx - 18, y: 42, width: 36, height: 15, rx: 7.5, class: "tree-now" }));
      g.append(svg("text", { x: cx, y: 53, class: "tree-now-text", "text-anchor": "middle" }, "NOW"));
    }
    if (i > 0) {
      const newYear = t.year !== terms[i - 1].year;
      g.append(svg("line", { x1: c.x, y1: 8, x2: c.x, y2: layout.height,
                             class: newYear ? "tree-divider is-year" : "tree-divider" }));
    }
  });
  return g;
}

function truncate(text: string, max: number): string {
  return text.length > max ? text.slice(0, max - 1).trimEnd() + "…" : text;
}
