#include <gtest/gtest.h>
#include "major.h"

using namespace std;

static MajorRules twoVersions() {
    MajorRules rules;
    MajorVersion before, after;
    before.id = "old";  before.declaredBefore = "2023SP";
    after.id  = "new";  after.declaredFrom    = "2023SP";
    rules.versions = { after, before };
    return rules;
}

TEST(VersionForTest, PicksByDeclarationTerm) {
    MajorRules rules = twoVersions();
    EXPECT_EQ(versionFor(rules, "2022FA")->id, "old");
    EXPECT_EQ(versionFor(rules, "2023WI")->id, "old");   // winter session is before spring
    EXPECT_EQ(versionFor(rules, "2023SP")->id, "new");   // boundary: "in or after Spring 2023"
    EXPECT_EQ(versionFor(rules, "2026FA")->id, "new");
}

TEST(VersionForTest, MalformedOrUncoveredTerm) {
    MajorRules rules = twoVersions();
    EXPECT_EQ(versionFor(rules, ""), nullptr);
    EXPECT_EQ(versionFor(rules, "Spring 2023"), nullptr);

    MajorRules onlyNew;
    onlyNew.versions = { twoVersions().versions[0] };
    EXPECT_EQ(versionFor(onlyNew, "2020FA"), nullptr);
}

TEST(SatisfiesItemTest, AnyAlternative) {
    vector<string> compilers{ "CS451", "CS651" };
    EXPECT_TRUE(satisfiesItem(compilers, "CS451"));
    EXPECT_TRUE(satisfiesItem(compilers, "cs 651"));
    EXPECT_FALSE(satisfiesItem(compilers, "CS450"));
}
