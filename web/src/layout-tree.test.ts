// Run with `npm test` (Node's built-in test runner; Node strips the TypeScript types).
import { test } from "node:test";
import assert from "node:assert/strict";
import { bandOf, columnAt, edgePath, layoutTree, SIZES } from "./layout-tree.ts";
import type { Course, Group, PlanEntry, Term } from "./types.ts";

const terms: Term[] = ["2024FA", "2025SP", "2025FA", "2026SP"].map((id, i) => ({
  id, label: id, year: 1 + Math.floor((i + 0) / 2), academicYear: "", isCurrent: false,
}));

function course(code: string, prereqs: string[] = []): Course {
  return { code, title: code, credits: 3, kind: "CS", area: "", prereqs, coreqs: [], note: "" };
}

const courses: Record<string, Course> = Object.fromEntries([
  course("CS110"), course("CS210", ["CS110"]), course("CS310", ["CS210", "CS220"]),
  course("CS220", ["CS110"]), course("CS240", ["CS110"]), course("CS410", ["CS310"]),
  course("MATH140"), course("MATH141", ["MATH140"]), course("ENGL101"),
].map((c) => [c.code, c]));

function entry(code: string, termId: string, group: Group = "cs", status: PlanEntry["status"] = "done"): PlanEntry {
  return { id: `${code}:${termId}`, courseCode: code, termId, status, isPlaceholder: false, group, unmetPrereqs: [] };
}

const node = (layout: ReturnType<typeof layoutTree>, code: string) => {
  const n = layout.nodes.find((x) => x.code === code);
  assert.ok(n, `no node ${code}`);
  return n;
};

test("a prerequisite chain stays in one lane", () => {
  const layout = layoutTree(terms, [
    entry("CS110", "2024FA"), entry("CS210", "2025SP"), entry("CS310", "2025FA"), entry("CS410", "2026SP"),
  ], courses);
  const ys = ["CS110", "CS210", "CS310", "CS410"].map((c) => node(layout, c).y);
  assert.deepEqual(new Set(ys).size, 1);
  assert.deepEqual(["CS110", "CS210", "CS310", "CS410"].map((c) => node(layout, c).column), [0, 1, 2, 3]);
});

test("two courses in the same term take different lanes", () => {
  const layout = layoutTree(terms, [
    entry("CS110", "2024FA"), entry("CS210", "2025SP"), entry("CS220", "2025SP"), entry("CS240", "2025SP"),
  ], courses);
  // CS210 is first by code, so it gets CS110's lane; the others fall back to the first free lane.
  assert.equal(node(layout, "CS210").lane, 0);
  assert.equal(node(layout, "CS220").lane, 1);
  assert.equal(node(layout, "CS240").lane, 2);
});

test("only the first prerequisite on the tree decides the lane", () => {
  const layout = layoutTree(terms, [
    entry("CS110", "2024FA"), entry("CS240", "2024FA"),                  // lanes 0 and 1
    entry("CS210", "2025SP"), entry("CS220", "2025SP"),                  // CS210 -> lane 0, CS220 -> lane 1
    entry("CS310", "2025FA"),                                            // first prereq CS210 -> lane 0
  ], courses);
  assert.equal(node(layout, "CS310").lane, node(layout, "CS210").lane);
});

test("node coordinates follow the column and lane", () => {
  const layout = layoutTree(terms, [entry("CS110", "2024FA"), entry("CS240", "2024FA")], courses, 200);
  const a = node(layout, "CS110");
  const b = node(layout, "CS240");
  assert.equal(a.x, SIZES.sidePad + (200 - SIZES.nodeWidth) / 2);
  assert.equal(b.y - a.y, SIZES.nodeHeight + SIZES.laneGap);
  assert.equal(layout.width, SIZES.sidePad * 2 + 4 * 200);
});

test("edges connect right-middle to left-middle with a Bézier", () => {
  assert.equal(edgePath(0, 10, 100, 50), "M 0 10 C 50 10, 50 50, 100 50");
  const layout = layoutTree(terms, [entry("CS110", "2024FA"), entry("CS210", "2025SP")], courses);
  assert.equal(layout.edges.length, 1);
  const e = layout.edges[0];
  const a = node(layout, "CS110");
  const b = node(layout, "CS210");
  assert.deepEqual([e.from, e.to], ["CS110", "CS210"]);
  assert.ok(e.path.startsWith(`M ${a.x + a.width} ${a.y + a.height / 2} `));
  assert.ok(e.path.endsWith(`${b.x} ${b.y + b.height / 2}`));
});

test("edges into courses not done are dashed", () => {
  const layout = layoutTree(terms, [
    entry("CS110", "2024FA"), entry("CS210", "2025SP"),
    entry("CS220", "2025SP", "cs", "in_progress"), entry("CS240", "2025FA", "cs", "planned"),
  ], courses);
  const dashed = Object.fromEntries(layout.edges.map((e) => [e.to, e.dashed]));
  assert.deepEqual(dashed, { CS210: false, CS220: true, CS240: true });
});

test("no edge when the prerequisite is missing or not earlier", () => {
  const layout = layoutTree(terms, [
    entry("CS210", "2025SP"),                               // CS110 not on the tree (e.g. waived)
    entry("CS110", "2025SP"),                               // same term as CS210: not an earlier term
  ], courses);
  assert.equal(layout.edges.length, 0);
});

test("edges cross bands", () => {
  const withMath = { ...courses, CS220: course("CS220", ["MATH140"]) };
  const layout = layoutTree(terms, [entry("MATH140", "2024FA", "math_science"), entry("CS220", "2025SP")], withMath);
  assert.equal(layout.edges.length, 1);
  assert.notEqual(node(layout, "MATH140").band, node(layout, "CS220").band);
});

test("bands stack in order, skip empty ones, and fit their lanes", () => {
  const layout = layoutTree(terms, [
    entry("ENGL101", "2024FA", "gen_ed"), entry("CS110", "2024FA"), entry("CS240", "2024FA"),
  ], courses);
  assert.deepEqual(layout.bands.map((b) => b.id), ["cs", "gen_ed"]);
  const [cs, gen] = layout.bands;
  assert.equal(cs.y, SIZES.headerHeight);
  assert.equal(cs.height, SIZES.bandPadTop + 2 * (SIZES.nodeHeight + SIZES.laneGap) - SIZES.laneGap + SIZES.bandPadBottom);
  assert.equal(gen.y, cs.y + cs.height + SIZES.bandGap);
  assert.equal(layout.height, gen.y + gen.height + SIZES.sidePad / 2);
});

test("electives sit with their subject", () => {
  assert.equal(bandOf("elective", "CS438"), "cs");
  assert.equal(bandOf("elective", "MUSIC106"), "gen_ed");
  assert.equal(bandOf("elective", "MATH130"), "math_science");
  assert.equal(bandOf("elective", "PHYSIC100"), "math_science");
  assert.equal(bandOf("math_science", "PHYSIC113"), "math_science");
  assert.equal(bandOf("gen_ed", "CS285L"), "gen_ed");
});

test("entries in unknown terms are skipped; a retaken course links from its latest attempt", () => {
  const layout = layoutTree(terms, [
    entry("CS110", "2024FA"), entry("CS110", "2025SP"), entry("CS210", "2025FA"), entry("CS999", "1999FA"),
  ], courses);
  assert.equal(layout.nodes.length, 3);
  assert.equal(layout.edges.length, 1);
  const second = layout.nodes.find((n) => n.code === "CS110" && n.column === 1)!;
  assert.ok(layout.edges[0].path.startsWith(`M ${second.x + second.width} `));
});

test("each node carries its plan entry id and missing prerequisites (for remove and warnings)", () => {
  const planned: PlanEntry = { ...entry("CS310", "2025FA", "cs", "planned"), id: "e3", unmetPrereqs: ["CS210"] };
  const layout = layoutTree(terms, [entry("CS110", "2024FA"), planned], courses);
  assert.equal(node(layout, "CS110").entryId, "CS110:2024FA");
  assert.deepEqual(node(layout, "CS110").unmetPrereqs, []);
  assert.equal(node(layout, "CS310").entryId, "e3");
  assert.deepEqual(node(layout, "CS310").unmetPrereqs, ["CS210"]);
});

test("columnAt finds the term column under a point, -1 outside", () => {
  const layout = layoutTree(terms, [entry("CS110", "2024FA")], courses, 200);
  const first = layout.columns[0];
  assert.equal(columnAt(layout, first.x), 0);                     // left edge belongs to the column
  assert.equal(columnAt(layout, first.x + 199), 0);
  assert.equal(columnAt(layout, first.x + 200), 1);               // next column starts here
  assert.equal(columnAt(layout, layout.columns[3].x + 100), 3);
  assert.equal(columnAt(layout, first.x - 1), -1);                // side padding
  assert.equal(columnAt(layout, layout.width), -1);
});
