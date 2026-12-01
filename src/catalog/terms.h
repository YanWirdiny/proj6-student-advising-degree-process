#pragma once
#include <string>

// Term ids look like "2023SP": four-digit year + season code.
// Seasons in calendar order: WI (winter session), SP (spring), SU (summer), FA (fall).

// Sortable number for a term id: termOrder("2023SP") < termOrder("2023FA") < termOrder("2024SP").
// Returns -1 when the id is malformed.
int termOrder(const std::string& termId);

inline bool isValidTerm(const std::string& termId) { return termOrder(termId) >= 0; }

// "2023SP" -> "Spring 2023"; "" when malformed.
std::string termLabel(const std::string& termId);

// Degree-audit term -> our id. Course lines use a two-digit year ("26FL", "24WR"), the catalog
// year a four-digit one ("2024FL"); seasons FL/SP/SU/WR. "26FL" -> "2026FA", "2024WR" -> "2024WI".
// "" when malformed.
std::string termFromAudit(const std::string& auditTerm);

// Term in session on a date: Jan -> WI, Feb-May -> SP, Jun-Aug -> SU, Sep-Dec -> FA.
std::string termForDate(int year, int month);

// The next fall or spring term: 2026FA -> 2027SP, 2027SP -> 2027FA, 2027SU -> 2027FA, 2027WI -> 2027SP.
// "" when malformed.
std::string nextRegularTerm(const std::string& termId);

// Academic years start in the fall: 2026FA, 2027WI, 2027SP, 2027SU all belong to 2026 ("2026-27").
// -1 when malformed.
int academicYearOf(const std::string& termId);
