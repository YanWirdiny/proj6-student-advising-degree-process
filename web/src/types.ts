// Mirrors doc/data-contract.md section 2.2. Change both together.

export type Status = "done" | "in_progress" | "planned" | "remaining";
export type Group = "cs" | "math_science" | "gen_ed" | "elective";

export interface Course {
  code: string;
  title: string;
  credits: number | null;
  kind: "CS" | "GEN_ED" | "DISTRIBUTION";
  area: string;
  prereqs: string[];
  coreqs: string[];
  note: string;
  termsOffered?: string[];
}

export interface Term {
  id: string;            // "2026FA"
  label: string;         // "Fall 2026"
  year: number;          // 1.. the student's year, counted from the first course's academic year
  academicYear: string;  // "2026–27"
  isCurrent: boolean;
}

export interface PlanEntry {
  id: string;
  courseCode: string;
  termId: string;
  status: Exclude<Status, "remaining">;
  isPlaceholder: boolean;
  group: Group;
  // Planned entries only: prerequisites no longer in an earlier term (e.g. removed). [] otherwise.
  unmetPrereqs: string[];
}

export interface RequirementItem {
  code: string;
  title: string;
  credits: number | null;
  status: Status;
  isPlaceholder: boolean;
  auditOnly: boolean;
  note: string;
  explanation: string;
  evidenceCourseCodes: string[];
  reviewReasons: string[];
}

export interface RequirementGroup { id: Group; name: string; done: number; total: number; items: RequirementItem[] }

export interface DashboardSummary {
  student: { name: string; firstName: string; initials: string; program: string; standing: string; expectedGrad: string };
  creditsEarned: number;
  creditsInProgress: number;
  creditsRequired: number;
  gpa: number | null;
  requirementsLeft: number;
  inProgressCount: number;
  needsReviewCount: number;
}

export interface Health { status: "ok"; courses: number; dataErrors: string[] }

// unmetPrereqs: 409 "unmet prerequisites"; dependentCourses: 409 on a move that breaks a later course.
export interface ApiError { error: string; unmetPrereqs?: string[]; dependentCourses?: string[] }

export interface SearchResult { course: Course; satisfies: string | null }
export interface SearchResponse { total: number; results: SearchResult[] }

export interface SearchQuery {
  q: string;
  group?: Group;
  subject?: string;
  limit?: number;
}

// ---- GET /api/me, POST /api/me/audit (doc/data-contract.md) ----

export interface AuditRecord {
  code: string;
  term: string;        // "2026FA"
  termLabel: string;   // "Fall 2026"
  credits: number;
  grade: string;       // "" while in progress; "T" for transfer
  status: "done" | "in_progress";
  source: "UMB" | "TRANSFER" | "AP";
  title: string;
}

export interface Me {
  student: {
    name: string;
    schoolId: string;
    major: string;
    programCode: string;
    catalogYear: string;
    catalogYearLabel: string;
    entryTerm: string;
    standing: string;
  };
  totals: {
    creditsEarned: number;
    creditsInProgress: number;
    gpa: number | null;
    reported: { creditsEarned: number | null; creditsInProgress: number | null; gpa: number | null };
  };
  records: AuditRecord[];
  requirements: { title: string; status: Status }[];
  warnings: string[];
}

// ---- GET /api/me/dashboard ----
export interface Dashboard {
  summary: DashboardSummary;
  terms: Term[];
  plan: PlanEntry[];
  courses: Record<string, Course>;
  requirements: RequirementGroup[];
  version: { id: string; label: string };
  warnings: string[];
}
