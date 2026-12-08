import { test } from "node:test";
import * as assert from "node:assert/strict";

import {
  matchesRequirementTab,
  type RequirementTab,
} from "./requirement-filter.ts";

import type { RequirementItem } from "./types.ts";

type FilterItem = Pick<RequirementItem, "status" | "reviewReasons">;

const tabs: RequirementTab[] = [
  "all",
  "remaining",
  "in_progress",
  "done",
  "needs_review",
];

const cases: {
  name: string;
  item: FilterItem;
  expectedTabs: RequirementTab[];
}[] = [
  {
    name: "remaining requirements appear in All and Remaining",
    item: { status: "remaining", reviewReasons: [] },
    expectedTabs: ["all", "remaining"],
  },
  {
    name: "planned requirements appear in All and Remaining",
    item: { status: "planned", reviewReasons: [] },
    expectedTabs: ["all", "remaining"],
  },
  {
    name: "in-progress requirements appear in All and In progress",
    item: { status: "in_progress", reviewReasons: [] },
    expectedTabs: ["all", "in_progress"],
  },
  {
    name: "completed requirements appear in All and Completed",
    item: { status: "done", reviewReasons: [] },
    expectedTabs: ["all", "done"],
  },
  {
    name: "missing verdicts appear in All and Needs review",
    item: {
      status: "remaining",
      reviewReasons: ["No verdict was found in the uploaded degree audit."],
    },
    expectedTabs: ["all", "needs_review"],
  },
  {
    name: "review reasons take precedence over completed status",
    item: {
      status: "done",
      reviewReasons: ["Supporting information requires verification."],
    },
    expectedTabs: ["all", "needs_review"],
  },
  {
    name: "in-progress requirements needing review use the review tab",
    item: {
      status: "in_progress",
      reviewReasons: ["Supporting information requires verification."],
    },
    expectedTabs: ["all", "needs_review"],
  },
];

for (const { name, item, expectedTabs } of cases) {
  test(name, () => {
    const actualTabs = tabs.filter((tab) =>
      matchesRequirementTab(item, tab)
    );

    assert.deepEqual(actualTabs, expectedTabs);
  });
}