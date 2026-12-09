import type { ApiError, Course, Dashboard, Health, Me, PlanEntry, SearchQuery, SearchResponse } from "./types";

// Thrown for any non-2xx response; carries the contract's error body.
// Fields written out (not `constructor(public status ...)`): Node's test runner only strips types
// and cannot run that shorthand, and plan-state tests import this file.
export class ApiRequestError extends Error {
  status: number;
  body: ApiError;
  constructor(status: number, body: ApiError) {
    super(body.error);
    this.status = status;
    this.body = body;
  }
}

async function request<T>(path: string, init?: RequestInit): Promise<T> {
  const res = await fetch(path, {
    ...init,
    headers: { "Content-Type": "application/json", ...init?.headers },
  });
  if (!res.ok) {
    const body = (await res.json().catch(() => ({ error: res.statusText }))) as ApiError;
    throw new ApiRequestError(res.status, body);
  }
  return (res.status === 204 ? undefined : await res.json()) as T;
}

function searchPath(query: SearchQuery): string {
  const params = new URLSearchParams({ q: query.q });
  if (query.group) params.set("group", query.group);
  if (query.subject) params.set("subject", query.subject);
  if (query.limit) params.set("limit", String(query.limit));
  return `/api/courses?${params}`;
}

export const api = {
  health: () => request<Health>("/api/health"),
  // Pass an AbortSignal so a newer search can cancel an older one still in flight.
  searchCourses: (query: SearchQuery, signal?: AbortSignal) =>
    request<SearchResponse>(searchPath(query), { signal }),
  course: (code: string) =>
    request<{ course: Course; satisfies: string | null }>(`/api/courses/${encodeURIComponent(code)}`),

  // The current student; ApiRequestError with status 404 when no audit was uploaded yet.
  me: () => request<Me>("/api/me"),
  // Sends the PDF as the request body. The server keeps only the parsed result.
  uploadAudit: (file: File) =>
    request<Me>("/api/me/audit", { method: "POST", body: file, headers: { "Content-Type": "application/pdf" } }),
  deleteAudit: () => request<void>("/api/me/audit", { method: "DELETE" }),
  dashboard: () => request<Dashboard>("/api/me/dashboard"),

  // ---- plan entries (doc/data-contract.md). A refusal throws ApiRequestError whose body carries
  //      unmetPrereqs (409 unmet prerequisites) or dependentCourses (409 on a move). ----
  addPlanEntry: (courseCode: string, termId: string) =>
    request<PlanEntry>("/api/plan/entries", { method: "POST", body: JSON.stringify({ courseCode, termId }) }),
  movePlanEntry: (id: string, termId: string) =>
    request<PlanEntry>(`/api/plan/entries/${encodeURIComponent(id)}`,
                       { method: "PATCH", body: JSON.stringify({ termId }) }),
  removePlanEntry: (id: string) =>
    request<void>(`/api/plan/entries/${encodeURIComponent(id)}`, { method: "DELETE" }),
};
