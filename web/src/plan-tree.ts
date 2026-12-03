// Draws the plan tree (DESIGN_HANDOFF.md section 3) as SVG from layoutTree's coordinates.
// Layout logic lives in layout-tree.ts (unit-tested); this file only paints.

import { displayCode } from "./format";
import { layoutTree, SIZES, type Band, type TreeLayout } from "./layout-tree";
import type { Dashboard, Term } from "./types";

const SVG = "http://www.w3.org/2000/svg";

function svg<K extends keyof SVGElementTagNameMap>(tag: K, attrs: Record<string, string | number> = {},
                                                   text?: string): SVGElementTagNameMap[K] {
  const node = document.createElementNS(SVG, tag);
  for (const [k, v] of Object.entries(attrs)) node.setAttribute(k, String(v));
  if (text !== undefined) node.textContent = text;
  return node;
}

const BAND_FILL: Record<Band, { color: string; opacity: number }> = {
  cs:           { color: "var(--umb-beacon-blue)", opacity: 0.07 },
  math_science: { color: "var(--umb-light-blue)",  opacity: 0.16 },
  gen_ed:       { color: "var(--umb-navy)",        opacity: 0.04 },
};

function truncate(text: string, max: number): string {
  return text.length > max ? text.slice(0, max - 1).trimEnd() + "…" : text;
}

// Year label centred over its terms ("Year 1 · 2023–24"), term label per column, NOW pill.
function header(layout: TreeLayout, terms: Term[], g: SVGGElement): void {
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
    // Divider before each column: thicker where a new academic year starts.
    if (i > 0) {
      const newYear = t.year !== terms[i - 1].year;
      g.append(svg("line", { x1: c.x, y1: 8, x2: c.x, y2: layout.height,
                             class: newYear ? "tree-divider is-year" : "tree-divider" }));
    }
  });
}

export function drawPlanTree(d: Dashboard, availableWidth: number): SVGSVGElement {
  const columnWidth = Math.max(156, (availableWidth - SIZES.sidePad * 2) / Math.max(1, d.terms.length));
  const layout = layoutTree(d.terms, d.plan, d.courses, columnWidth);

  const root = svg("svg", {
    width: layout.width, height: layout.height, viewBox: `0 0 ${layout.width} ${layout.height}`,
    class: "plan-tree", role: "group", "aria-label": "Courses by term, with prerequisite links",
  });

  // Bands behind everything.
  for (const b of layout.bands) {
    const fill = BAND_FILL[b.id];
    root.append(svg("rect", { x: SIZES.sidePad / 2, y: b.y, width: layout.width - SIZES.sidePad, height: b.height,
                              rx: 12, fill: fill.color, "fill-opacity": fill.opacity }));
    root.append(svg("text", { x: SIZES.sidePad, y: b.y + 16, class: "tree-band-label" }, b.label));
  }

  const headerGroup = svg("g");
  header(layout, d.terms, headerGroup);
  root.append(headerGroup);

  // Edges under the nodes.
  for (const e of layout.edges)
    root.append(svg("path", { d: e.path, class: e.dashed ? "tree-edge is-dashed" : "tree-edge" }));

  for (const n of layout.nodes) {
    const course = d.courses[n.code];
    const title = course?.title ?? "";
    const g = svg("g", { class: `tree-node is-${n.status}`, transform: `translate(${n.x} ${n.y})`, tabindex: 0 });
    g.append(svg("title", {}, `${displayCode(n.code)} ${title}`.trim() +
                              ` · ${{ done: "completed", in_progress: "in progress", planned: "planned" }[n.status]}`));
    g.append(svg("rect", { width: n.width, height: n.height, rx: SIZES.nodeHeight / 2 }));
    g.append(svg("text", { x: n.width / 2, y: 20, class: "tree-node-code", "text-anchor": "middle" }, displayCode(n.code)));
    g.append(svg("text", { x: n.width / 2, y: 34, class: "tree-node-title", "text-anchor": "middle" }, truncate(title, 24)));
    root.append(g);
  }
  return root;
}
