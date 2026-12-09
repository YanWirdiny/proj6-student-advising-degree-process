// What the student can do to a planned course in the plan tree: drag it to another term (mouse,
// touch, pen), move it one term with ← / →, and remove it with its ✕ or Delete. Each only asks
// the page (a callback); the page calls the server and redraws. plan-tree.ts attaches these to
// the planned courses it draws.

import { svg } from "./dom";
import { displayCode } from "./format";
import { columnAt, type TreeLayout, type TreeNode } from "./layout-tree";
import { adjacentTerm } from "./plan-model";
import type { PlanEntry, Term } from "./types";

const DRAG_START = 5;      // px before a press becomes a drag (below it is a click)
const EDGE_SCROLL = 48;    // px from the scroller's edge where it scrolls sideways
const SCROLL_STEP = 12;    // px scrolled per pointer move near an edge

// Pointer dragging of one planned course. The course follows the pointer; the term column under it
// is highlighted; dropping on another plannable term calls `move`, anything else (or Esc) puts it
// back. `zones`: the drop zones drawn per column; `plannable`: term ids a course may go to.
export function addDrag(root: SVGSVGElement, g: SVGGElement, n: TreeNode, layout: TreeLayout,
                        zones: SVGRectElement[], plannable: Set<string>, move: (termId: string) => void): void {
  const home = `translate(${n.x} ${n.y})`;

  g.addEventListener("pointerdown", (down: PointerEvent) => {
    if (down.button !== 0 || (down.target as Element).closest(".tree-remove")) return;   // the ✕ is a click
    const scroller = root.parentElement;
    const startScroll = scroller?.scrollLeft ?? 0;
    let dragging = false;
    let target = -1;   // column index of a valid drop, or -1

    const highlight = (column: number) => {
      zones.forEach((z, i) => z.classList.toggle("is-target", i === column && i === target));
    };

    const onMove = (ev: PointerEvent) => {
      const dx = ev.clientX - down.clientX;
      const dy = ev.clientY - down.clientY;
      if (!dragging) {
        if (Math.hypot(dx, dy) < DRAG_START) return;
        dragging = true;
        root.classList.add("is-dragging");
        g.classList.add("is-dragged");
        root.append(g);   // drawn above the other courses while dragged
      }
      if (scroller) {     // near an edge: scroll the tree sideways
        const r = scroller.getBoundingClientRect();
        if (ev.clientX > r.right - EDGE_SCROLL) scroller.scrollLeft += SCROLL_STEP;
        else if (ev.clientX < r.left + EDGE_SCROLL) scroller.scrollLeft -= SCROLL_STEP;
      }
      const scrolled = (scroller?.scrollLeft ?? 0) - startScroll;
      g.setAttribute("transform", `translate(${n.x + dx + scrolled} ${n.y + dy})`);
      const column = columnAt(layout, ev.clientX - root.getBoundingClientRect().left);
      const termId = column >= 0 ? layout.columns[column].termId : "";
      target = termId && termId !== n.termId && plannable.has(termId) ? column : -1;
      highlight(column);
    };

    const finish = (drop: boolean) => {
      g.removeEventListener("pointermove", onMove);
      g.removeEventListener("pointerup", onUp);
      g.removeEventListener("pointercancel", onCancel);
      document.removeEventListener("keydown", onKey);
      if (g.hasPointerCapture(down.pointerId)) g.releasePointerCapture(down.pointerId);
      root.classList.remove("is-dragging");
      highlight(-1);
      if (!dragging) return;   // it was a click
      if (drop && target >= 0) {
        g.classList.add("is-saving");   // stays where it was dropped until the redraw
        move(layout.columns[target].termId);
      } else {
        g.classList.remove("is-dragged");
        g.setAttribute("transform", home);
      }
    };
    const onUp = () => finish(true);
    const onCancel = () => finish(false);
    const onKey = (e: KeyboardEvent) => { if (e.key === "Escape") finish(false); };

    g.setPointerCapture(down.pointerId);
    g.addEventListener("pointermove", onMove);
    g.addEventListener("pointerup", onUp);
    g.addEventListener("pointercancel", onCancel);
    document.addEventListener("keydown", onKey);
  });
}

// ← / → on the focused course: one plannable term earlier or later.
export function addArrowKeys(g: SVGGElement, terms: Term[], termId: string, move: (termId: string) => void): void {
  g.addEventListener("keydown", (e) => {
    if (e.key !== "ArrowLeft" && e.key !== "ArrowRight") return;
    e.preventDefault();
    const next = adjacentTerm(terms, termId, e.key === "ArrowRight" ? 1 : -1);
    if (next) move(next.id);
  });
}

// The ✕ on a planned course: shown on hover or focus (CSS), a button for keyboards and screen
// readers, and Delete / Backspace on the course itself.
export function addRemove(node: SVGGElement, width: number, entry: PlanEntry, term: string,
                          onRemove: (entry: PlanEntry) => void): void {
  const label = `Remove ${displayCode(entry.courseCode)} from ${term}`;
  const button = svg("g", { class: "tree-remove", role: "button", tabindex: 0, "aria-label": label,
                            transform: `translate(${width - 8} 8)` });
  button.append(svg("title", {}, label), svg("circle", { r: 9 }),
                svg("text", { y: 4, "text-anchor": "middle" }, "✕"));
  const remove = (e: Event) => { e.preventDefault(); e.stopPropagation(); onRemove(entry); };
  button.addEventListener("click", remove);
  button.addEventListener("keydown", (e) => { if (e.key === "Enter" || e.key === " ") remove(e); });
  node.addEventListener("keydown", (e) => { if (e.key === "Delete" || e.key === "Backspace") remove(e); });
  node.append(button);
}
