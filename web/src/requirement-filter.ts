import type { RequirementItem } from "./types";

export type RequirementTab =
  | "all"
  | "remaining"
  | "in_progress"
  | "done"
  | "needs_review";

export function matchesRequirementTab(
  item: Pick<RequirementItem, "status" | "reviewReasons">,
  tab: RequirementTab
): boolean {
  const needsReview = item.reviewReasons.length > 0;

  if (tab === "all") {
    return true;
  }

  if (tab === "needs_review") {
    return needsReview;
  }

  if (needsReview) {
    return false;
  }

  if (tab === "remaining") {
    return item.status === "remaining" || item.status === "planned";
  }

  return item.status === tab;
}