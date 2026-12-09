// The student's dashboard data, shared by every part of the page that shows the plan: the
// Dashboard page and the navbar search. One copy, fetched once, refetched after each change, and
// every listener told. Without it, a course added from search would not appear in the tree until a
// reload, and the search buttons would not know what is already planned.
//
// Built by a factory so tests can pass fake API calls (src/plan-state.test.ts). The app uses the
// shared `planState` at the bottom. Imports carry ".ts" for the test runner.

import { api, ApiRequestError } from "./api.ts";
import { refusalMessage } from "./plan-model.ts";
import type { Course, Dashboard, PlanEntry } from "./types.ts";

// What the store needs from the server: the two calls, so tests can replace them.
export interface PlanApi {
  dashboard: () => Promise<Dashboard>;
  addPlanEntry: (courseCode: string, termId: string) => Promise<PlanEntry>;
  removePlanEntry: (id: string) => Promise<void>;
  movePlanEntry: (id: string, termId: string) => Promise<PlanEntry>;
}

// null: no degree audit uploaded yet (the server answers 404), so there is no plan.
export type PlanData = Dashboard | null;
export type Listener = (data: PlanData) => void;

export type AddResult = { ok: true; entry: PlanEntry } | { ok: false; message: string };
export type RemoveResult = { ok: true } | { ok: false; message: string };

export interface PlanState {
  current(): PlanData | undefined;              // undefined: never loaded
  load(): Promise<PlanData>;                    // cached after the first answer; calls in flight share one request
  refresh(): Promise<PlanData>;                 // always asks the server again
  subscribe(listener: Listener): () => void;    // called with every new answer; returns "unsubscribe"
  addCourse(course: Course, termId: string): Promise<AddResult>;
  removeEntry(id: string): Promise<RemoveResult>;   // a planned entry ("e3"); always allowed by the server
  // Moves a planned entry. The server checks the new term; `coreqs` (the course's) word a refusal.
  moveEntry(id: string, termId: string, coreqs?: string[]): Promise<RemoveResult>;
}

export const UNREACHABLE = "Cannot reach the advisor server. Is it running on port 8080?";

export function createPlanState(server: PlanApi): PlanState {
  let data: PlanData | undefined;
  let pending: Promise<PlanData> | undefined;
  let latest = 0;                                // number of the newest request: older answers are ignored
  const listeners = new Set<Listener>();

  function fetchNow(): Promise<PlanData> {
    const mine = ++latest;
    const request = server.dashboard()
      .then((d): PlanData => d)
      .catch((err: unknown): PlanData => {
        if (err instanceof ApiRequestError && err.status === 404) return null;   // no audit yet
        throw err;
      })
      .then((answer) => {
        if (mine === latest) {                   // a newer request may have started meanwhile
          data = answer;
          for (const listener of [...listeners]) listener(answer);
        }
        return mine === latest ? answer : (data ?? null);
      })
      .finally(() => { if (pending === request) pending = undefined; });
    pending = request;
    return request;
  }

  return {
    current: () => data,

    load() {
      if (data !== undefined) return Promise.resolve(data);
      return pending ?? fetchNow();
    },

    refresh: () => fetchNow(),

    subscribe(listener) {
      listeners.add(listener);
      return () => { listeners.delete(listener); };
    },

    async addCourse(course, termId) {
      let entry: PlanEntry;
      try {
        entry = await server.addPlanEntry(course.code, termId);
      } catch (err) {
        if (err instanceof ApiRequestError) return { ok: false, message: refusalMessage(err.body, course.coreqs) };
        return { ok: false, message: UNREACHABLE };
      }
      // Saved. Refresh so the tree, the requirements and the search buttons all show it. If the
      // refresh fails the course is still planned; the next load shows it.
      await fetchNow().catch(() => undefined);
      return { ok: true, entry };
    },

    async removeEntry(id) {
      try {
        await server.removePlanEntry(id);
      } catch (err) {
        if (err instanceof ApiRequestError) return { ok: false, message: refusalMessage(err.body) };
        return { ok: false, message: UNREACHABLE };
      }
      // Removed. The refresh brings the courses that lost a prerequisite (their unmetPrereqs).
      await fetchNow().catch(() => undefined);
      return { ok: true };
    },

    async moveEntry(id, termId, coreqs = []) {
      try {
        await server.movePlanEntry(id, termId);
      } catch (err) {
        if (err instanceof ApiRequestError) return { ok: false, message: refusalMessage(err.body, coreqs) };
        return { ok: false, message: UNREACHABLE };
      }
      await fetchNow().catch(() => undefined);
      return { ok: true };
    },
  };
}

// The one the app uses.
export const planState = createPlanState(api);
