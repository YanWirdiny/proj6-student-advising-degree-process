#pragma once
#include <string>
#include "types.h"
using namespace std;

// The version of the major a student follows, chosen by the term they declared the major
// ("2023SP"). nullptr when the term is malformed or no version covers it.
const MajorVersion* versionFor(const MajorRules& rules, const string& declaredTerm);

// True when `code` satisfies the item (one of its alternatives).
bool satisfiesItem(const vector<string>& alternatives, const string& code);
