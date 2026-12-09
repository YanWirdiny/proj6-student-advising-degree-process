// Run with `npm test` (Node's built-in test runner; Node strips the TypeScript types).
import { test } from "node:test";
import assert from "node:assert/strict";
import { ApiRequestError } from "./api.ts";
import { createPlanState, UNREACHABLE, type PlanApi, type PlanData } from "./plan-state.ts";
import type { Course, Dashboard, PlanEntry } from "./types.ts";

// Just enough of a dashboard to tell answers apart.
function dashboard(tag: string): Dashboard {
  return { warnings: [tag] } as unknown as Dashboard;
}
const tagOf = (d: PlanData | undefined) => (d ? d.warnings[0] : d);

const cs341: Course = { code: "CS341", title: "", credits: 3, kind: "CS", area: "", prereqs: ["CS310"],
                        coreqs: ["CS341L"], note: "" };
const planned: PlanEntry = { id: "e1", courseCode: "CS341", termId: "2027SP", status: "planned",
                             isPlaceholder: false, group: "cs", unmetPrereqs: [] };

// A fake server that counts calls. `answers` are returned in order; an Error is thrown instead.
function fakeServer(answers: (Dashboard | Error)[], add: () => Promise<PlanEntry> = async () => planned,
                    remove: () => Promise<void> = async () => undefined,
                    move: () => Promise<PlanEntry> = async () => planned) {
  const calls = { dashboard: 0, add: 0, remove: [] as string[], move: [] as string[] };
  const server: PlanApi = {
    dashboard: async () => {
      const a = answers[Math.min(calls.dashboard++, answers.length - 1)];
      if (a instanceof Error) throw a;
      return a;
    },
    addPlanEntry: () => { calls.add++; return add(); },
    removePlanEntry: (id) => { calls.remove.push(id); return remove(); },
    movePlanEntry: (id, termId) => { calls.move.push(`${id}->${termId}`); return move(); },
  };
  return { server, calls };
}

// A promise the test resolves when it wants.
function deferred<T>() {
  let resolve!: (v: T) => void;
  const promise = new Promise<T>((r) => { resolve = r; });
  return { promise, resolve };
}

test("load fetches once, and calls in flight share the request", async () => {
  const { server, calls } = fakeServer([dashboard("first")]);
  const state = createPlanState(server);
  assert.equal(state.current(), undefined);
  const [a, b] = await Promise.all([state.load(), state.load()]);
  assert.equal(calls.dashboard, 1);
  assert.equal(tagOf(a), "first");
  assert.equal(tagOf(b), "first");
  await state.load();
  assert.equal(calls.dashboard, 1);   // cached
  assert.equal(tagOf(state.current()), "first");
});

test("no audit yet (404) is an empty plan, not an error", async () => {
  const { server } = fakeServer([new ApiRequestError(404, { error: "no degree audit uploaded yet" })]);
  const state = createPlanState(server);
  const seen: PlanData[] = [];
  state.subscribe((d) => seen.push(d));
  assert.equal(await state.load(), null);
  assert.deepEqual(seen, [null]);
});

test("a server that cannot be reached: load fails and the next load tries again", async () => {
  const { server, calls } = fakeServer([new TypeError("fetch failed"), dashboard("back")]);
  const state = createPlanState(server);
  await assert.rejects(state.load());
  assert.equal(state.current(), undefined);
  assert.equal(tagOf(await state.load()), "back");
  assert.equal(calls.dashboard, 2);
});

test("refresh always asks again and tells every listener; unsubscribe stops it", async () => {
  const { server, calls } = fakeServer([dashboard("one"), dashboard("two"), dashboard("three")]);
  const state = createPlanState(server);
  const seen: string[] = [];
  const stop = state.subscribe((d) => seen.push(String(tagOf(d))));
  await state.load();
  await state.refresh();
  stop();
  await state.refresh();
  assert.equal(calls.dashboard, 3);
  assert.deepEqual(seen, ["one", "two"]);
  assert.equal(tagOf(state.current()), "three");
});

test("an older answer arriving late does not replace a newer one", async () => {
  const slow = deferred<Dashboard>();
  const fast = deferred<Dashboard>();
  const queue = [slow, fast];
  const state = createPlanState({ dashboard: () => queue.shift()!.promise, addPlanEntry: async () => planned,
                                  removePlanEntry: async () => undefined, movePlanEntry: async () => planned });
  const seen: string[] = [];
  state.subscribe((d) => seen.push(String(tagOf(d))));
  const first = state.refresh();
  const second = state.refresh();
  fast.resolve(dashboard("new"));
  await second;
  slow.resolve(dashboard("old"));
  await first;
  assert.equal(tagOf(state.current()), "new");
  assert.deepEqual(seen, ["new"]);
});

test("addCourse: saved, then the plan is refreshed for everyone", async () => {
  const { server, calls } = fakeServer([dashboard("before"), dashboard("after")]);
  const state = createPlanState(server);
  await state.load();
  const seen: string[] = [];
  state.subscribe((d) => seen.push(String(tagOf(d))));
  const result = await state.addCourse(cs341, "2027SP");
  assert.deepEqual(result, { ok: true, entry: planned });
  assert.equal(calls.add, 1);
  assert.deepEqual(seen, ["after"]);
});

test("addCourse: a refusal is worded for people and nothing is refetched", async () => {
  const refusal = new ApiRequestError(409, { error: "unmet prerequisites", unmetPrereqs: ["CS310", "CS341L"] });
  const { server, calls } = fakeServer([dashboard("only")], async () => { throw refusal; });
  const state = createPlanState(server);
  await state.load();
  const result = await state.addCourse(cs341, "2027SP");
  assert.deepEqual(result, {
    ok: false,
    message: "Plan CS 310 in an earlier term first. Plan CS 341L in the same term or earlier.",
  });
  assert.equal(calls.dashboard, 1);
});

test("addCourse: an unreachable server says so", async () => {
  const { server } = fakeServer([dashboard("only")], async () => { throw new TypeError("fetch failed"); });
  const result = await createPlanState(server).addCourse(cs341, "2027SP");
  assert.deepEqual(result, { ok: false, message: UNREACHABLE });
});

test("addCourse: saved even when the refresh afterwards fails", async () => {
  const { server } = fakeServer([dashboard("before"), new TypeError("fetch failed")]);
  const state = createPlanState(server);
  await state.load();
  const result = await state.addCourse(cs341, "2027SP");
  assert.equal(result.ok, true);
  assert.equal(tagOf(state.current()), "before");   // kept until a refresh works
});

test("removeEntry: removed, then the plan is refreshed for everyone", async () => {
  const { server, calls } = fakeServer([dashboard("before"), dashboard("after")]);
  const state = createPlanState(server);
  await state.load();
  const seen: string[] = [];
  state.subscribe((d) => seen.push(String(tagOf(d))));
  assert.deepEqual(await state.removeEntry("e1"), { ok: true });
  assert.deepEqual(calls.remove, ["e1"]);
  assert.deepEqual(seen, ["after"]);
});

test("removeEntry: a refusal or an unreachable server is reported, nothing refetched", async () => {
  const gone = new ApiRequestError(404, { error: "unknown plan entry e9" });
  const refused = fakeServer([dashboard("only")], undefined, async () => { throw gone; });
  const state = createPlanState(refused.server);
  await state.load();
  assert.deepEqual(await state.removeEntry("e9"), { ok: false, message: "Unknown plan entry e9" });
  assert.equal(refused.calls.dashboard, 1);

  const down = fakeServer([dashboard("only")], undefined, async () => { throw new TypeError("fetch failed"); });
  assert.deepEqual(await createPlanState(down.server).removeEntry("e1"), { ok: false, message: UNREACHABLE });
});

test("moveEntry: moved, then the plan is refreshed for everyone", async () => {
  const { server, calls } = fakeServer([dashboard("before"), dashboard("after")]);
  const state = createPlanState(server);
  await state.load();
  const seen: string[] = [];
  state.subscribe((d) => seen.push(String(tagOf(d))));
  assert.deepEqual(await state.moveEntry("e1", "2027FA"), { ok: true });
  assert.deepEqual(calls.move, ["e1->2027FA"]);
  assert.deepEqual(seen, ["after"]);
});

test("moveEntry: a refusal is worded for people and nothing is refetched", async () => {
  const refusal = new ApiRequestError(409, { error: "planned courses need CS210 earlier", dependentCourses: ["CS310"] });
  const { server, calls } = fakeServer([dashboard("only")], undefined, undefined, async () => { throw refusal; });
  const state = createPlanState(server);
  await state.load();
  assert.deepEqual(await state.moveEntry("e1", "2027FA"), { ok: false, message: "CS 310 needs this course earlier." });
  assert.equal(calls.dashboard, 1);
});
