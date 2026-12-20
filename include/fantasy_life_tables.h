#pragma once

#include "platform_types.h"

static const u32 FL_EXTDATA_ID_USA = 0x00001132u;
static const u32 FL_EXTDATA_ID_EUR = 0x00001131u;
static const u32 FL_EXTDATA_ID_JPN = 0x000006D2u;

static const u32 FL_MAX_DOSH        = 99999999u; // Verified in-game 8-digit cap
static const u32 FL_MAX_EXP         = 9999999u;  // Conservative safe EXP cap (gain 1 EXP in-game to sync level)
static const u32 FL_MAX_LIFE_STARS  = 999999u;   // Conservative u24-safe cap (started Lives only)

const char* flGetLifeName(u32 lifeId);
const char* flGetRankName(u8 rank);
const char* flGetGenderName(u8 gender);
