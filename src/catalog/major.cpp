#include "major.h"
#include <algorithm>
#include "course_code.h"
#include "terms.h"

using namespace std;

const MajorVersion* versionFor(const MajorRules& rules, const string& declaredTerm) {
    int term = termOrder(declaredTerm);
    if (term < 0) return nullptr;
    for (const MajorVersion& v : rules.versions) {
        if (!v.declaredFrom.empty()   && term <  termOrder(v.declaredFrom))   continue;
        if (!v.declaredBefore.empty() && term >= termOrder(v.declaredBefore)) continue;
        return &v;
    }
    return nullptr;
}

bool satisfiesItem(const vector<string>& alternatives, const string& code) {
    return find(alternatives.begin(), alternatives.end(), normalizeCode(code)) != alternatives.end();
}
