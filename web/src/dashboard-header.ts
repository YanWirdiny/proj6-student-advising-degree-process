// Dashboard header (DESIGN_HANDOFF.md section 2): the welcome line and three stat cards
// (credits earned, GPA, requirements not completed).

import { el } from "./dom";
import type { Dashboard } from "./types";

export function dashboardHeader(d: Dashboard): HTMLElement {
  const s = d.summary;
  const welcome = el("div");
  welcome.append(
    el("h1", "", `Welcome back, ${s.student.firstName}`),
    el("p", "muted", [s.student.program, s.student.standing,
                      s.student.expectedGrad && `Expected graduation ${s.student.expectedGrad}`]
                     .filter(Boolean).join(" · ")),
  );

  const stats = el("div", "stat-row");
  stats.append(creditsCard(d), gpaCard(d), notCompletedCard(d));
  const row = el("section", "dash-header");
  row.append(welcome, stats);
  return row;
}

function creditsCard(d: Dashboard): HTMLElement {
  const s = d.summary;
  const track = el("div", "progress-track");
  const fill = el("div", "progress-fill");
  fill.style.width = `${Math.min(100, (s.creditsEarned / s.creditsRequired) * 100)}%`;
  track.append(fill);
  track.setAttribute("role", "progressbar");
  track.setAttribute("aria-valuenow", String(s.creditsEarned));
  track.setAttribute("aria-valuemax", String(s.creditsRequired));
  const card = el("div", "stat-card");
  card.append(el("div", "stat-label", "Credits earned"),
              el("div", "stat-value", `${s.creditsEarned} / ${s.creditsRequired}`), track);
  return card;
}

function gpaCard(d: Dashboard): HTMLElement {
  const gpa = d.summary.gpa;
  const card = el("div", "stat-card");
  card.append(el("div", "stat-label", "GPA"),
              el("div", "stat-value is-navy", gpa === null ? "—" : gpa.toFixed(2)),
              el("div", "stat-check", gpa === null ? "No graded courses yet"
                                      : gpa >= 2 ? "Good standing" : "Below the 2.0 minimum"));
  return card;
}

// Requirements whose status is not done: in progress, planned and review items included.
function notCompletedCard(d: Dashboard): HTMLElement {
  const s = d.summary;
  const card = el("div", "stat-card");
  card.append(el("div", "stat-label", "Not completed"),
              el("div", "stat-value is-navy", String(s.requirementsLeft)),
              el("div", "stat-check", `${s.inProgressCount} in progress · ${s.needsReviewCount} need review`),
              el("p", "muted", "The total includes requirements awaiting review."));
  return card;
}
