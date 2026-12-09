// Degree Audit page: the student drops their degree-audit PDF; the server parses it and the page
// shows what was read so the student can check it before the dashboard relies on it.

import { api, ApiRequestError } from "./api";
import { el } from "./dom";
import { displayCode } from "./format";
import { planState } from "./plan-state";
import type { AuditRecord, Me, Status } from "./types";

const MAX_BYTES = 5 * 1024 * 1024;   // same limit as the server (kMaxAuditBytes)

function button(label: string, className: string, onClick: () => void): HTMLButtonElement {
  const b = el("button", className, label);
  b.type = "button";
  b.addEventListener("click", onClick);
  return b;
}

const STATUS_LABEL: Record<Status, string> = {
  done: "Complete",
  in_progress: "In progress",
  planned: "Planned",
  remaining: "Incomplete",
};

function statusChip(status: Status): HTMLElement {
  return el("span", `chip chip-${status}`, STATUS_LABEL[status]);
}

function errorMessage(err: unknown): string {
  if (err instanceof ApiRequestError) return err.message;
  return "Cannot reach the advisor server. Is it running on port 8080?";
}

// ---------- drop zone ----------

function dropZone(onFile: (file: File) => void, compact: boolean): HTMLElement {
  const zone = el("div", compact ? "dropzone is-compact" : "dropzone");
  zone.tabIndex = 0;
  zone.setAttribute("role", "button");
  zone.setAttribute("aria-label", "Upload your degree audit PDF");

  const input = el("input");
  input.type = "file";
  input.accept = "application/pdf,.pdf";
  input.hidden = true;

  const icon = el("div", "dropzone-icon", "⬆");
  icon.setAttribute("aria-hidden", "true");
  const title = el("p", "dropzone-title", compact ? "Replace with a newer audit" : "Drop your degree audit PDF here");
  const hint = el("p", "dropzone-hint", "or click to browse · PDF only · max 5 MB · the file itself is not kept");
  zone.append(icon, title, hint, input);

  const pick = () => input.click();
  zone.addEventListener("click", pick);
  zone.addEventListener("keydown", (e) => {
    if (e.key === "Enter" || e.key === " ") { e.preventDefault(); pick(); }
  });
  input.addEventListener("change", () => {
    if (input.files?.[0]) onFile(input.files[0]);
    input.value = "";   // picking the same file again still fires "change"
  });

  // Drag-and-drop: highlight while a file is over the zone.
  zone.addEventListener("dragover", (e) => { e.preventDefault(); zone.classList.add("is-over"); });
  zone.addEventListener("dragleave", () => zone.classList.remove("is-over"));
  zone.addEventListener("drop", (e) => {
    e.preventDefault();
    zone.classList.remove("is-over");
    const file = e.dataTransfer?.files[0];
    if (file) onFile(file);
  });
  return zone;
}

// ---------- results ----------

function matches(ours: number | null, theirs: number | null, tolerance: number): boolean | null {
  if (ours === null || theirs === null) return null;
  return Math.abs(ours - theirs) <= tolerance;
}

function statCard(label: string, value: string, check: boolean | null): HTMLElement {
  const card = el("div", "stat-card");
  card.append(el("div", "stat-label", label), el("div", "stat-value", value));
  if (check !== null)
    card.append(el("div", check ? "stat-check is-ok" : "stat-check is-off",
                    check ? "✓ matches the audit" : "⚠ differs from the audit"));
  return card;
}

function recordsTable(records: AuditRecord[]): HTMLElement {
  const sorted = [...records].sort((a, b) => a.term.localeCompare(b.term) || a.code.localeCompare(b.code));
  const table = el("table", "audit-table");
  const head = el("thead");
  const headRow = el("tr");
  for (const h of ["Term", "Course", "Title", "Credits", "Grade", "Status", "Source"]) headRow.append(el("th", "", h));
  head.append(headRow);
  const body = el("tbody");
  for (const r of sorted) {
    const row = el("tr");
    row.append(
      el("td", "", r.termLabel),
      el("td", "cell-code", displayCode(r.code)),
      el("td", "cell-title", r.title),
      el("td", "cell-num", r.credits.toFixed(2)),
      el("td", "", r.grade || "—"),
    );
    const status = el("td");
    status.append(statusChip(r.status));
    row.append(status, el("td", "", r.source === "TRANSFER" ? "Transfer" : r.source));
    body.append(row);
  }
  table.append(head, body);
  const wrap = el("div", "table-wrap");
  wrap.append(table);
  return wrap;
}

function results(me: Me, onFile: (file: File) => void, onRemove: () => void): HTMLElement {
  const root = el("div", "audit-results");
  const s = me.student;
  const t = me.totals;

  const header = el("section", "card audit-student");
  const id = s.schoolId ? ` · ID •••${s.schoolId.slice(-4)}` : "";
  header.append(
    el("h2", "", s.name),
    el("p", "muted", `${s.major}${id}`),
    el("p", "muted", `Catalog ${s.catalogYearLabel} · ${s.standing} · ${me.records.length} courses read`),
  );

  const stats = el("div", "stat-row");
  stats.append(
    statCard("Credits earned", String(t.creditsEarned), matches(t.creditsEarned, t.reported.creditsEarned, 0.01)),
    statCard("In progress", String(t.creditsInProgress), matches(t.creditsInProgress, t.reported.creditsInProgress, 0.01)),
    statCard("GPA", t.gpa === null ? "—" : t.gpa.toFixed(3), matches(t.gpa, t.reported.gpa, 0.001)),
  );
  header.append(stats);
  root.append(header);

  if (me.warnings.length > 0) {
    const box = el("section", "card audit-warnings");
    box.append(el("h3", "", `Please check (${me.warnings.length})`));
    const list = el("ul");
    for (const w of me.warnings) list.append(el("li", "", w));
    box.append(list);
    root.append(box);
  }

  const reqs = el("section", "card");
  reqs.append(el("h3", "", "Requirements on the audit"));
  const reqList = el("ul", "audit-reqs");
  for (const r of me.requirements) {
    const li = el("li");
    li.append(statusChip(r.status), el("span", "", r.title));
    reqList.append(li);
  }
  reqs.append(reqList);
  root.append(reqs);

  const courses = el("section", "card");
  courses.append(el("h3", "", "Courses read from the audit"), recordsTable(me.records));
  root.append(courses);

  // Replace or remove. Removal asks inline (no browser dialog).
  const actions = el("section", "audit-actions");
  const remove = button("Remove this audit", "btn-secondary", () => {
    const confirmRow = el("div", "confirm-row");
    confirmRow.append(
      el("span", "", "Remove the parsed audit from this computer?"),
      button("Remove", "btn-danger", onRemove),
      button("Cancel", "btn-secondary", () => confirmRow.replaceWith(remove)),
    );
    remove.replaceWith(confirmRow);
  });
  actions.append(dropZone(onFile, true), remove);
  root.append(actions);
  return root;
}

// ---------- page ----------

export function renderAuditPage(container: HTMLElement): void {
  const status = el("div", "audit-status");
  status.setAttribute("role", "status");
  const body = el("div");
  container.replaceChildren(el("h1", "", "Degree Audit"), status, body);

  function setStatus(message: string, isError = false): void {
    status.textContent = message;
    status.classList.toggle("is-error", isError);
  }

  function showEmpty(): void {
    const intro = el("p", "muted",
      "Upload the degree audit PDF from WISER. The advisor reads your courses, grades and requirement " +
      "status from it; nothing else is needed.");
    body.replaceChildren(intro, dropZone(upload, false));
  }

  function show(me: Me): void {
    body.replaceChildren(results(me, upload, remove));
  }

  async function upload(file: File): Promise<void> {
    const isPdf = file.type === "application/pdf" || file.name.toLowerCase().endsWith(".pdf");
    if (!isPdf) return setStatus(`"${file.name}" is not a PDF.`, true);
    if (file.size > MAX_BYTES) return setStatus(`"${file.name}" is larger than 5 MB.`, true);

    setStatus(`Reading "${file.name}"…`);
    body.classList.add("is-busy");
    try {
      const me = await api.uploadAudit(file);
      setStatus(`Read ${me.records.length} courses from "${file.name}".`);
      show(me);
      // The upload may have removed planned courses it shows as taken: refresh the shared plan
      // so the search buttons and the Dashboard match. A failure here waits for the next load.
      planState.refresh().catch(() => undefined);
    } catch (err) {
      setStatus(errorMessage(err), true);
    } finally {
      body.classList.remove("is-busy");
    }
  }

  async function remove(): Promise<void> {
    try {
      await api.deleteAudit();
      setStatus("The audit was removed.");
      showEmpty();
      planState.refresh().catch(() => undefined);   // the plan went with the audit
    } catch (err) {
      setStatus(errorMessage(err), true);
    }
  }

  setStatus("Loading…");
  api.me()
    .then((me) => { setStatus(""); show(me); })
    .catch((err: unknown) => {
      if (err instanceof ApiRequestError && err.status === 404) { setStatus(""); showEmpty(); }
      else setStatus(errorMessage(err), true);
    });
}
