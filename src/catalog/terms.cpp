#include "terms.h"
#include <cctype>

using namespace std;

static const string kSeasons[]     = { "WI", "SP", "SU", "FA" };
static const string kSeasonNames[] = { "Winter", "Spring", "Summer", "Fall" };

static int seasonIndex(const string& termId) {
    if (termId.size() != 6) return -1;
    for (int i = 0; i < 4; ++i)
        if (termId.compare(4, 2, kSeasons[i]) == 0) return i;
    return -1;
}

int termOrder(const string& termId) {
    int season = seasonIndex(termId);
    if (season < 0) return -1;
    for (int i = 0; i < 4; ++i)
        if (!isdigit(static_cast<unsigned char>(termId[i]))) return -1;
    return stoi(termId.substr(0, 4)) * 4 + season;
}

string termLabel(const string& termId) {
    if (termOrder(termId) < 0) return "";
    return kSeasonNames[seasonIndex(termId)] + " " + termId.substr(0, 4);
}

string termFromAudit(const string& auditTerm) {
    if (auditTerm.size() != 4 && auditTerm.size() != 6) return "";
    size_t digits = auditTerm.size() - 2;
    for (size_t i = 0; i < digits; ++i)
        if (!isdigit(static_cast<unsigned char>(auditTerm[i]))) return "";
    string season = auditTerm.substr(digits);
    if      (season == "FL") season = "FA";
    else if (season == "WR") season = "WI";
    else if (season != "SP" && season != "SU") return "";
    string year = digits == 2 ? "20" + auditTerm.substr(0, 2) : auditTerm.substr(0, 4);
    return year + season;
}

string termForDate(int year, int month) {
    const char* season = month == 1 ? "WI" : month <= 5 ? "SP" : month <= 8 ? "SU" : "FA";
    return to_string(year) + season;
}

string nextRegularTerm(const string& termId) {
    if (termOrder(termId) < 0) return "";
    int year = stoi(termId.substr(0, 4));
    string season = termId.substr(4);
    if (season == "FA") return to_string(year + 1) + "SP";
    if (season == "WI") return to_string(year) + "SP";
    return to_string(year) + "FA";   // SP or SU
}

int academicYearOf(const string& termId) {
    if (termOrder(termId) < 0) return -1;
    int year = stoi(termId.substr(0, 4));
    return termId.substr(4) == "FA" ? year : year - 1;
}
