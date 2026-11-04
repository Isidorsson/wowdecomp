#pragma once

// Shadows WarcraftXL/Seams.h for ConsoleBaseTests: the CVar seams are DLL imports, and these tests run without the runtime.
namespace wxl::seam::ConsoleVar {
    namespace DeleteCharacterCVars {
        inline void After() {}
    }

    namespace DeleteAccountCVars {
        inline void After() {}
    }

    namespace Initialize {
        inline void Before(const char*) {}
        inline void After(const char*) {}
    }

    namespace InternalSet {
        inline void Before(void*, const char*, bool, bool, bool, bool) {}
    }
}
