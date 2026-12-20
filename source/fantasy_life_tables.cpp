#include "fantasy_life_tables.h"

#include <stdio.h>

const char* flGetLifeName(u32 lifeId) {
    // Verified from real US + Origin Island DLC saves:
    //   9  = Paladin
    //   13 = Cook
    //   17 = Wizard
    // Unverified IDs return a clear fallback label rather than guessing.
    switch (lifeId) {
        case 0:  return "None";
        case 9:  return "Paladin";
        case 13: return "Cook";
        case 17: return "Wizard";
        default: {
            static char buf[20];
            snprintf(buf, sizeof(buf), "Life #%u", (unsigned)lifeId);
            return buf;
        }
    }
}

const char* flGetRankName(u8 rank) {
    switch (rank) {
        case 0:  return "Unstarted";
        case 1:  return "Fledgling";
        case 2:  return "Apprentice";
        case 3:  return "Apprentice+";
        case 4:  return "Adept";
        case 5:  return "Expert";
        case 6:  return "Master";
        case 7:  return "Hero";
        case 8:  return "Legend";
        case 9:  return "Demi-Creator";
        case 10: return "Creator";
        default: return "Unknown";
    }
}

const char* flGetGenderName(u8 gender) {
    switch (gender) {
        case 1:  return "Male";
        case 2:  return "Female";
        default: return "Unknown";
    }
}
