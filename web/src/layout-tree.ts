// Plan tree layout (DESIGN_HANDOFF.md section 3). Pure function: terms + plan entries + courses in,
// coordinates out. No DOM, so it runs under `node --test` (src/layout-tree.test.ts).
//
// Columns are terms; bands group courses (CS, Math & Science, General Education); inside a band
// each course takes a lane. A course goes in the same lane as its first prerequisite when that
// slot is free, so prerequisite chains stay on one straight line.

import type { Course, Group, PlanEntry, Status, Term } from "./types.ts";

export type Band = "cs" | "math_science" | "gen_ed";

export const BANDS: { id: Band; label: string }[] = [
  { id: "cs", label: "COMPUTER SCIENCE" },
  { id: "math_science", label: "MATH & SCIENCE" },
  { id: "gen_ed", label: "GENERAL EDUCATION" },
];

export const SIZES = {
  nodeWidth: 136,
  nodeHeight: 46,
  laneGap: 14,         // vertical space between two lanes
  headerHeight: 64,    // year row + term row + NOW pill
  bandGap: 12,
  bandPadTop: 26,      // room for the band label
  bandPadBottom: 12,
  sidePad: 24,
};

export interface TreeNode {
  code: string;
  entryId: string;          // PlanEntry.id: "e3" for a planned course (removable), "r:..." from the audit
  unmetPrereqs: string[];   // planned course that lost a prerequisite: drawn with a warning
  termId: string;
  status: Exclude<Status, "remaining">;
  band: Band;
  column: number;
  lane: number;
  x: number;           // top-left corner
  y: number;
  width: number;
  height: number;
}

export interface TreeEdge {
  from: string;        // prerequisite course code
  to: string;
  path: string;        // SVG path, cubic Bézier
  dashed: boolean;     // into an in-progress or planned course
}

export interface TreeBand { id: Band; label: string; y: number; height: number }
export interface TreeColumn { termId: string; x: number; width: number }

export interface TreeLayout {
  nodes: TreeNode[];
  edges: TreeEdge[];
  bands: TreeBand[];
  columns: TreeColumn[];
  width: number;
  height: number;
}

// Electives sit with their subject: CS electives in the CS band, MATH/PHYSIC ones in Math & Science,
// anything else in General Education.
export function bandOf(group: Group, code: string): Band {
  if (group === "cs" || group === "math_science") return group;
  if (group === "elective" && /^CS\d/.test(code)) return "cs";
  if (group === "elective" && /^(MATH|PHYSIC)\d/.test(code)) return "math_science";
  return "gen_ed";
}

// From the right middle of one node to the left middle of the next, control points halfway.
export function edgePath(x1: number, y1: number, x2: number, y2: number): string {
  const mx = (x1 + x2) / 2;
  return `M ${x1} ${y1} C ${mx} ${y1}, ${mx} ${y2}, ${x2} ${y2}`;
}

export function layoutTree(
  terms: Term[],
  entries: PlanEntry[],
  courses: Record<string, Course>,
  columnWidth = 168,
): TreeLayout {
  const S = SIZES;
  const columnOf = new Map(terms.map((t, i) => [t.id, i]));
  const rowHeight = S.nodeHeight + S.laneGap;

  // Earlier terms first so prerequisites are placed before the courses that need them.
  const ordered = entries
    .filter((e) => columnOf.has(e.termId))
    .map((e) => ({ e, column: columnOf.get(e.termId)!, band: bandOf(e.group, e.courseCode) }))
    .sort((a, b) => a.column - b.column || a.e.courseCode.localeCompare(b.e.courseCode));

  // ---- lanes ----
  const occupied = new Map<Band, Map<number, Set<number>>>();   // band -> lane -> columns used
  const placed: { code: string; band: Band; column: number; lane: number; entry: PlanEntry }[] = [];

  const isFree = (band: Band, lane: number, column: number) =>
    !occupied.get(band)?.get(lane)?.has(column);
  const take = (band: Band, lane: number, column: number) => {
    if (!occupied.has(band)) occupied.set(band, new Map());
    const lanes = occupied.get(band)!;
    if (!lanes.has(lane)) lanes.set(lane, new Set());
    lanes.get(lane)!.add(column);
  };

  for (const { e, column, band } of ordered) {
    let lane = -1;
    for (const prereq of courses[e.courseCode]?.prereqs ?? []) {
      const source = latestBefore(placed, prereq, column);
      if (source && source.band === band) {
        if (isFree(band, source.lane, column)) lane = source.lane;
        break;   // only the first prerequisite on the tree decides
      }
    }
    if (lane < 0) for (lane = 0; !isFree(band, lane, column); lane++);
    take(band, lane, column);
    placed.push({ code: e.courseCode, band, column, lane, entry: e });
  }

  // ---- bands, stacked under the header; empty bands are left out ----
  const bands: TreeBand[] = [];
  let y = S.headerHeight;
  for (const { id, label } of BANDS) {
    const lanes = occupied.get(id);
    if (!lanes) continue;
    const laneCount = Math.max(...lanes.keys()) + 1;
    const height = S.bandPadTop + laneCount * rowHeight - S.laneGap + S.bandPadBottom;
    bands.push({ id, label, y, height });
    y += height + S.bandGap;
  }
  const bandY = new Map(bands.map((b) => [b.id, b.y]));

  // ---- nodes ----
  const nodes: TreeNode[] = placed.map((p) => ({
    code: p.code,
    entryId: p.entry.id,
    unmetPrereqs: p.entry.unmetPrereqs ?? [],
    termId: p.entry.termId,
    status: p.entry.status,
    band: p.band,
    column: p.column,
    lane: p.lane,
    x: S.sidePad + p.column * columnWidth + (columnWidth - S.nodeWidth) / 2,
    y: bandY.get(p.band)! + S.bandPadTop + p.lane * rowHeight,
    width: S.nodeWidth,
    height: S.nodeHeight,
  }));

  // ---- edges: every prerequisite on the tree in an earlier term ----
  const edges: TreeEdge[] = [];
  for (const target of nodes) {
    for (const prereq of courses[target.code]?.prereqs ?? []) {
      const source = latestBefore(nodes, prereq, target.column);
      if (!source) continue;
      edges.push({
        from: prereq,
        to: target.code,
        path: edgePath(source.x + source.width, source.y + source.height / 2,
                       target.x, target.y + target.height / 2),
        dashed: target.status !== "done",
      });
    }
  }

  const last = bands[bands.length - 1];
  return {
    nodes,
    edges,
    bands,
    columns: terms.map((t, i) => ({ termId: t.id, x: S.sidePad + i * columnWidth, width: columnWidth })),
    width: S.sidePad * 2 + terms.length * columnWidth,
    height: (last ? last.y + last.height : S.headerHeight) + S.sidePad / 2,
  };
}

// The last placement of `code` in a column before `column` (a retaken course appears twice).
function latestBefore<T extends { code: string; column: number }>(items: T[], code: string, column: number): T | undefined {
  let best: T | undefined;
  for (const item of items)
    if (item.code === code && item.column < column && (!best || item.column > best.column)) best = item;
  return best;
}

// Index of the term column under `x` (SVG coordinates, as in TreeColumn.x), or -1 outside every
// column. Used while dragging a planned course to find the term it would move to.
export function columnAt(layout: TreeLayout, x: number): number {
  return layout.columns.findIndex((c) => x >= c.x && x < c.x + c.width);
}
