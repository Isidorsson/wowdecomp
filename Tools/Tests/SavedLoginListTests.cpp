#include <string>
#include "WoW/Source/Glue/SavedLoginList.h"
#include "Tools/Tests/Check.h"

// The login screen remembers every account it logged in with, newest first, in one CVar (SavedLoginList.h).

static std::string Names(const SavedLoginList& list) {
    std::string names;
    for (const SavedLogin& entry : list) {
        names += (names.empty() ? "" : ",") + entry.name;
    }
    return names;
}

TEST(AnEmptyOrMissingValueHoldsNoLogins) {
    CHECK(DecodeSavedLogins("").empty());
    CHECK(DecodeSavedLogins(nullptr).empty());
}

TEST(LoginsRoundTripWithNamesPasswordsAndOrder) {
    SavedLoginList list = RememberLogin(RememberLogin({}, "QABOT", "pw1"), "CLOTIC", "pw2");
    SavedLoginList back = DecodeSavedLogins(EncodeSavedLogins(list).c_str());

    CHECK(Names(back) == "CLOTIC,QABOT");
    CHECK(FindLogin(back, "QABOT")->password == "pw1");
    CHECK(FindLogin(back, "CLOTIC")->password == "pw2");
}

// Config.wtf splits a SET line on spaces, commas, semicolons and quotes; the value must hold none of them.
TEST(TheValueHoldsOnlyHexAndSeparators) {
    const std::string password = "p\"; :=|\\\n ,x";
    std::string value = EncodeSavedLogins(RememberLogin({}, "A", password));

    CHECK(value.find_first_not_of("0123456789ABCDEF:|") == std::string::npos);
    CHECK(FindLogin(DecodeSavedLogins(value.c_str()), "A")->password == password);
}

TEST(RememberingAnAccountAgainMovesItFirstWithItsNewPassword) {
    SavedLoginList list = RememberLogin(RememberLogin(RememberLogin({}, "A", "1"), "B", "2"), "A", "3");

    CHECK(Names(list) == "A,B");
    CHECK(FindLogin(list, "A")->password == "3");
}

TEST(NamesCompareWithoutCaseAndAreKeptUpperCase) {
    SavedLoginList list = RememberLogin(RememberLogin({}, "qabot", "1"), "QaBot", "2");

    CHECK(Names(list) == "QABOT");
    CHECK(FindLogin(list, "qabot")->password == "2");
}

TEST(ABlankNameIsNotRemembered) {
    CHECK(RememberLogin({}, "", "pw").empty());
}

TEST(ForgettingDropsOnlyTheNamedAccount) {
    SavedLoginList list = ForgetLogin(RememberLogin(RememberLogin({}, "A", "1"), "B", "2"), "a");

    CHECK(Names(list) == "B");
    CHECK(FindLogin(list, "A") == nullptr);
    CHECK(Names(ForgetLogin(list, "Z")) == "B");
}

TEST(MalformedEntriesAreSkipped) {
    std::string good = EncodeSavedLogins(RememberLogin({}, "A", "1"));
    // Odd hex, missing fields, no colon, and entries joined by another separator
    std::string value = "ZZ:11|" + good + "|4:|:41|ABC|41:1|41;42:31";

    CHECK(Names(DecodeSavedLogins(value.c_str())) == "A");
}

TEST(AnEmptyPasswordIsKept) {
    SavedLoginList back = DecodeSavedLogins(EncodeSavedLogins(RememberLogin({}, "A", "")).c_str());

    CHECK(FindLogin(back, "A") != nullptr);
    CHECK(FindLogin(back, "A")->password.empty());
}

TEST(TheOldestLoginsAreDroppedToFitAConfigLine) {
    SavedLoginList list;
    for (int i = 0; i < 60; i++) {
        list = RememberLogin(list, "ACCOUNT" + std::to_string(i), "PASSWORD1234567");
    }

    CHECK(EncodeSavedLogins(list).size() <= SAVED_LOGINS_MAX_VALUE);
    CHECK(list.size() < 60);
    CHECK(list.front().name == "ACCOUNT59");
    CHECK(FindLogin(list, "ACCOUNT0") == nullptr);
}
