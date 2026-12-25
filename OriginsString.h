#pragma once

namespace helen {
    /** @brief Borrowed Win32 FString passed to the Origins GFx subtitle wrappers. */
    struct OriginsString final {
        /** @brief Engine-owned UTF-16 storage including the trailing zero for nonempty strings. */
        const wchar_t* Data;
        /** @brief Occupied code units including the optional terminator. */
        int Count;
        /** @brief Allocation bound used to reject inconsistent native rows. */
        int Capacity;
    };
}
