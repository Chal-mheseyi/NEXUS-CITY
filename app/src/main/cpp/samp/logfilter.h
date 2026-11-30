#pragma once
#include <cstring>

// Very frequent debug lines are skipped: each one cost a disk write and made the game lag.
static inline bool FLogIsNoisy(const char* m)
{
    static const char* const prefixes[] = {
        "Touch event", "onTouchEvent", "m_rectArea", "Point is in rect",
        "SetMaterial", "Texture:", "WARNING! No tex", "Error: Texture (",
        "ApplyAnimation", "ClearAnimation", "TryLoadModel", "New Widget",
        "ScrShowTextDraw", "TogglePlayerControllable", "CreateObjectSnapShot",
        "GiveWeapon", "rled error", "Stop:"
    };
    for (const char* p : prefixes)
        if (std::strncmp(m, p, std::strlen(p)) == 0) return true;
    return std::strstr(m, " loaded from ") != nullptr;
}
