# Requirement explanations

## Goal
Help advisors understand why each degree requirement is satisfied,
in progress, unmet, or needs manual review.

This work addresses the project brief's questions about what satisfies
a requirement and what information should be shown to an advisor.

## Planned scope
- Show the courses or credits counted toward each requirement.
- Explain what remains for unmet requirements.
- Distinguish missing information or unsupported checks from unmet requirements.
- Keep explanations consistent between the backend and dashboard.
- Add tests and update the data contract.

## Acceptance criteria
- Satisfied requirements show the evidence used to satisfy them.
- In-progress courses are clearly distinguished from completed courses.
- Unmet requirements explain the remaining courses or credits where known.
- Requirements that cannot be evaluated reliably show "Needs review"
  with a reason.
- Existing C++ and frontend tests pass, along with new tests for these cases.

## Out of scope
- Course-plan editing and drag-and-drop.
- Automatic course recommendations.
- Implementing every currently unsupported degree rule.

## Status
Planning and implementation in progress.