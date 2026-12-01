#pragma once
#include <string>
#include "app.h"
#include "audit_parser.h"
using namespace std;

// GET /api/me/dashboard body (doc/data-contract.md): everything the Dashboard page shows, built
// from the uploaded audit, the catalog and the major rules through the Advisor.
//   summary       stat cards and the welcome header
//   terms         columns of the plan tree, from the first course's term to expected graduation
//   plan          the student's courses placed in their terms (done / in progress)
//   courses       details of every real course the page references
//   requirements  the four requirement groups with each item's status
//   version       which version of the major applies; warnings: assumptions made
// `currentTerm` ("2026FA") marks the NOW column; passed in so tests don't depend on the clock.
json dashboardJson(const AppData& app, const AuditData& audit, const string& currentTerm);

// Credits per fall/spring term assumed when estimating graduation.
constexpr double kCreditsPerTerm = 15;

// "Baptiste, Nadia R" -> first "Nadia", display "Nadia R Baptiste", initials "NB".
struct DisplayName { string first, full, initials; };
DisplayName displayName(const string& auditName);

// Last term of the student's courses, pushed later by the fall/spring terms the remaining
// credits need at kCreditsPerTerm. "" when there are no courses.
string expectedGraduation(const AuditData& audit, double creditsStillNeeded);
