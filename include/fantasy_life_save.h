#pragma once

#include "platform_types.h"
#include "fantasy_life_tables.h"

#include <stddef.h>
#include <string>
#include <vector>

static const int FL_FILE_COUNT        = 6;
static const int FL_SLOT_COUNT        = 3;
static const int FL_LIFE_ENTRY_COUNT  = 21;
static const u32 FL_FSD_FILE_SIZE     = 0x3B400u; // 242,688 bytes
static const u32 FL_FSD_PAYLOAD_LEN   = 0x3B3F0u; // 242,672 bytes
static const u32 FL_FSD_CRC_START     = 0x0Du;
static const u32 FL_SLOT_MAGIC        = 0x3F00A170u;

extern const char* const FL_EXTDATA_FILES[FL_FILE_COUNT];

enum SaveSourceType {
    SOURCE_NONE = 0,
    SOURCE_EXTDATA_LIVE,
    SOURCE_CHECKPOINT_FOLDER,
    SOURCE_TEST_FOLDER
};

enum SaveRegion {
    REGION_UNKNOWN = 0,
    REGION_USA,
    REGION_EUR,
    REGION_JPN
};

struct SaveSourceInfo {
    SaveSourceType type;
    SaveRegion region;
    u32 extdataId;
    char label[64];
    char subLabel[96];
    char dirPath[256];

    SaveSourceInfo();
};

struct RawExtDataSet {
    bool loaded;
    bool present[FL_FILE_COUNT];
    std::vector<u8> files[FL_FILE_COUNT];
    char errorMessage[192];

    RawExtDataSet();
};

struct LifeProgress {
    u32 lifeId;
    u32 stars;
    u8 rank;
    bool started;
};

struct FantasyLifeSlotSummary {
    int slotIndex;
    bool occupied;
    bool crcOk;
    bool mirrorMatches;
    u32 storedCrc;
    u32 computedCrc;
    u32 saveCount;

    char name[32];
    char pet1Name[32];
    char pet2Name[32];
    u8 gender;
    u32 currentLifeId;
    u32 level;
    u32 pointsRemaining;
    u32 exp;
    u32 bliss;
    u32 dosh;
    u32 playTimeSeconds;
    u32 bagCapacity;
    float maxHp;
    float maxSp;

    int startedLifeCount;
    LifeProgress startedLives[FL_LIFE_ENTRY_COUNT];

    FantasyLifeSlotSummary();
};

struct FantasyLifeSaveSummary {
    bool valid;
    bool editableRegion;
    SaveRegion detectedRegion;
    u32 extdataId;
    char refusalReason[192];

    u32 fileSizes[FL_FILE_COUNT];
    u32 storedCrcs[FL_FILE_COUNT];
    u32 computedCrcs[FL_FILE_COUNT];
    bool fileCrcOk[FL_FILE_COUNT];
    bool mirrorOk[FL_SLOT_COUNT];

    int occupiedSlotCount;
    FantasyLifeSlotSummary slots[FL_SLOT_COUNT];

    FantasyLifeSaveSummary();
};

const char* flGetRegionCode(SaveRegion reg);
const char* flGetSourceTag(SaveSourceType type);

u32 flComputeFsdCrc32(const u8* data, size_t size, u32 payloadLen = FL_FSD_PAYLOAD_LEN);
bool flVerifyFsdBuffer(const std::vector<u8>& buf, u32& outStoredCrc, u32& outCalcCrc, std::string& outErr);
bool flParseExtDataSet(const RawExtDataSet& raw, const SaveSourceInfo& src, FantasyLifeSaveSummary& outSummary);

static const int FL_MAX_CHAR_NAME_LEN = 7; // 0x1FCAC..0x1FCBB (16 bytes = 7 UTF-16LE chars + null)
static const int FL_MAX_PET_NAME_LEN  = 8; // 0x2FFEE..0x2FFFF (18 bytes = 8 UTF-16LE chars + null)

// M2/M3/M4 write helpers
bool flUpdateSlotCrcAndMirror(RawExtDataSet& raw, int slotIndex);
bool flSetSlotDosh(RawExtDataSet& raw, int slotIndex, u32 newDosh);
bool flSetSlotExp(RawExtDataSet& raw, int slotIndex, u32 newExp);
bool flSetSlotLifeStars(RawExtDataSet& raw, int slotIndex, u32 lifeId, u32 newStars);
bool flSetSlotName(RawExtDataSet& raw, int slotIndex, const char* newName);
bool flSetSlotGender(RawExtDataSet& raw, int slotIndex, u8 newGender);
bool flSetSlotPetName(RawExtDataSet& raw, int slotIndex, int petIndex, const char* newName);
