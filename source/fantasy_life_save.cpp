#include "fantasy_life_save.h"

#include <stdio.h>
#include <string.h>

const char* const FL_EXTDATA_FILES[FL_FILE_COUNT] = {
    "fl_ext0.fsd",
    "fl_ext1.fsd",
    "fl_ext2.fsd",
    "_fl_ext0.fsd",
    "_fl_ext1.fsd",
    "_fl_ext2.fsd"
};

// Verified US + Origin Island DLC offsets (docs/SAVE_FORMAT.md)
static const size_t OFF_HEADER_CRC      = 0x00000;
static const size_t OFF_HEADER_LEN1     = 0x00004;
static const size_t OFF_HEADER_LEN2     = 0x00008;
static const size_t OFF_SLOT_MAGIC      = 0x00010;
static const size_t OFF_SAVE_COUNT      = 0x00018;
static const size_t OFF_BAG_CAPACITY    = 0x1FAAC;
static const size_t OFF_GENDER          = 0x1FAB7;
static const size_t OFF_LIFE_TABLE      = 0x1FC58;
static const size_t OFF_CHAR_NAME       = 0x1FCAC;
static const size_t OFF_LEVEL           = 0x1FCBC;
static const size_t OFF_POINTS_REM      = 0x1FCC0;
static const size_t OFF_EXP             = 0x1FCC4;
static const size_t OFF_BLISS           = 0x1FCC8;
static const size_t OFF_DOSH            = 0x1FCCC;
static const size_t OFF_PLAYTIME        = 0x1FCD0;
static const size_t OFF_CURRENT_LIFE    = 0x1FCD8;
static const size_t OFF_MAX_HP          = 0x1FCDC;
static const size_t OFF_MAX_SP          = 0x1FCE0;
static const size_t OFF_PET1_NAME       = 0x2FFEE;
static const size_t OFF_PET2_NAME       = 0x30000;

static inline u16 readU16LE(const u8* p) {
    return (u16)(p[0] | ((u16)p[1] << 8));
}

static inline u32 readU32LE(const u8* p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static inline void writeU16LE(u8* p, u16 v) {
    p[0] = (u8)(v & 0xFFu);
    p[1] = (u8)((v >> 8) & 0xFFu);
}

static inline void writeU32LE(u8* p, u32 v) {
    p[0] = (u8)(v & 0xFFu);
    p[1] = (u8)((v >> 8) & 0xFFu);
    p[2] = (u8)((v >> 16) & 0xFFu);
    p[3] = (u8)((v >> 24) & 0xFFu);
}

static inline float readF32LE(const u8* p) {
    u32 bits = readU32LE(p);
    float f = 0.0f;
    memcpy(&f, &bits, sizeof(float));
    return f;
}

static void readUtf16LeAscii(const u8* data, size_t offset, int maxChars, char* out, size_t outSize) {
    if (!out || outSize == 0) return;
    size_t pos = 0;
    for (int i = 0; i < maxChars && pos + 1 < outSize; i++) {
        u16 ch = readU16LE(data + offset + (size_t)i * 2);
        if (ch == 0) break;
        if (ch >= 32 && ch < 127) {
            out[pos++] = (char)ch;
        } else {
            out[pos++] = '?';
        }
    }
    out[pos] = '\0';
}

SaveSourceInfo::SaveSourceInfo()
    : type(SOURCE_NONE), region(REGION_UNKNOWN), extdataId(0) {
    label[0] = '\0';
    subLabel[0] = '\0';
    dirPath[0] = '\0';
}

RawExtDataSet::RawExtDataSet() : loaded(false) {
    for (int i = 0; i < FL_FILE_COUNT; i++) {
        present[i] = false;
    }
    errorMessage[0] = '\0';
}

FantasyLifeSlotSummary::FantasyLifeSlotSummary()
    : slotIndex(0), occupied(false), crcOk(false), mirrorMatches(false),
      storedCrc(0), computedCrc(0), saveCount(0), gender(0), currentLifeId(0),
      level(0), pointsRemaining(0), exp(0), bliss(0), dosh(0),
      playTimeSeconds(0), bagCapacity(0), maxHp(0.0f), maxSp(0.0f),
      startedLifeCount(0) {
    name[0] = '\0';
    pet1Name[0] = '\0';
    pet2Name[0] = '\0';
    memset(startedLives, 0, sizeof(startedLives));
}

FantasyLifeSaveSummary::FantasyLifeSaveSummary()
    : valid(false), editableRegion(false), detectedRegion(REGION_UNKNOWN),
      extdataId(0), occupiedSlotCount(0) {
    refusalReason[0] = '\0';
    for (int i = 0; i < FL_FILE_COUNT; i++) {
        fileSizes[i] = 0;
        storedCrcs[i] = 0;
        computedCrcs[i] = 0;
        fileCrcOk[i] = false;
    }
    for (int s = 0; s < FL_SLOT_COUNT; s++) {
        mirrorOk[s] = false;
        slots[s].slotIndex = s;
    }
}

const char* flGetRegionCode(SaveRegion reg) {
    switch (reg) {
        case REGION_USA: return "USA";
        case REGION_EUR: return "EUR";
        case REGION_JPN: return "JPN";
        default:         return "UNK";
    }
}

const char* flGetSourceTag(SaveSourceType type) {
    switch (type) {
        case SOURCE_EXTDATA_LIVE:      return "EXTDATA";
        case SOURCE_CHECKPOINT_FOLDER: return "CKPT";
        case SOURCE_TEST_FOLDER:       return "TEST";
        default:                       return "NONE";
    }
}

u32 flComputeFsdCrc32(const u8* data, size_t size, u32 payloadLen) {
    if (!data || size < FL_FSD_CRC_START + payloadLen) {
        return 0;
    }
    u32 crc = 0xFFFFFFFFu;
    const u8* p = data + FL_FSD_CRC_START;
    for (u32 i = 0; i < payloadLen; i++) {
        crc ^= (u32)p[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

bool flVerifyFsdBuffer(const std::vector<u8>& buf, u32& outStoredCrc, u32& outCalcCrc, std::string& outErr) {
    outStoredCrc = 0;
    outCalcCrc = 0;
    if (buf.size() != FL_FSD_FILE_SIZE) {
        char msg[96];
        snprintf(msg, sizeof(msg), "Unexpected file size %lu (expected %u)",
                 (unsigned long)buf.size(), (unsigned)FL_FSD_FILE_SIZE);
        outErr = msg;
        return false;
    }

    const u8* d = buf.data();
    outStoredCrc = readU32LE(d + OFF_HEADER_CRC);
    u32 len1 = readU32LE(d + OFF_HEADER_LEN1);
    u32 len2 = readU32LE(d + OFF_HEADER_LEN2);
    if (len1 != FL_FSD_PAYLOAD_LEN || len2 != FL_FSD_PAYLOAD_LEN) {
        char msg[96];
        snprintf(msg, sizeof(msg), "Unexpected header lengths (0x%X / 0x%X)",
                 (unsigned)len1, (unsigned)len2);
        outErr = msg;
        return false;
    }

    outCalcCrc = flComputeFsdCrc32(d, buf.size(), len1);
    if (outCalcCrc != outStoredCrc) {
        char msg[96];
        snprintf(msg, sizeof(msg), "CRC-32 mismatch (stored 0x%08X, calc 0x%08X)",
                 (unsigned)outStoredCrc, (unsigned)outCalcCrc);
        outErr = msg;
        return false;
    }

    outErr.clear();
    return true;
}

bool flParseExtDataSet(const RawExtDataSet& raw, const SaveSourceInfo& src, FantasyLifeSaveSummary& outSummary) {
    outSummary = FantasyLifeSaveSummary();
    outSummary.detectedRegion = src.region;
    outSummary.extdataId = src.extdataId;
    outSummary.editableRegion = (src.region == REGION_USA);

    if (!raw.loaded) {
        snprintf(outSummary.refusalReason, sizeof(outSummary.refusalReason),
                 "%s", raw.errorMessage[0] ? raw.errorMessage : "Failed to load ExtData files.");
        return false;
    }

    for (int i = 0; i < FL_FILE_COUNT; i++) {
        if (!raw.present[i]) {
            snprintf(outSummary.refusalReason, sizeof(outSummary.refusalReason),
                     "Missing required ExtData file: %s", FL_EXTDATA_FILES[i]);
            return false;
        }
        outSummary.fileSizes[i] = (u32)raw.files[i].size();
        std::string err;
        outSummary.fileCrcOk[i] = flVerifyFsdBuffer(
            raw.files[i], outSummary.storedCrcs[i], outSummary.computedCrcs[i], err);
        if (!outSummary.fileCrcOk[i]) {
            snprintf(outSummary.refusalReason, sizeof(outSummary.refusalReason),
                     "%s failed integrity check: %s", FL_EXTDATA_FILES[i], err.c_str());
            return false;
        }
    }

    for (int s = 0; s < FL_SLOT_COUNT; s++) {
        outSummary.mirrorOk[s] = (raw.files[s] == raw.files[s + FL_SLOT_COUNT]);

        FantasyLifeSlotSummary& slot = outSummary.slots[s];
        slot.slotIndex = s;
        slot.crcOk = outSummary.fileCrcOk[s] && outSummary.fileCrcOk[s + FL_SLOT_COUNT];
        slot.mirrorMatches = outSummary.mirrorOk[s];
        slot.storedCrc = outSummary.storedCrcs[s];
        slot.computedCrc = outSummary.computedCrcs[s];

        const u8* d = raw.files[s].data();
        u32 magic = readU32LE(d + OFF_SLOT_MAGIC);
        slot.occupied = (magic == FL_SLOT_MAGIC);
        if (!slot.occupied) {
            continue;
        }

        outSummary.occupiedSlotCount++;
        slot.saveCount       = readU32LE(d + OFF_SAVE_COUNT);
        slot.bagCapacity     = readU32LE(d + OFF_BAG_CAPACITY);
        slot.gender          = d[OFF_GENDER];
        readUtf16LeAscii(d, OFF_CHAR_NAME, FL_MAX_CHAR_NAME_LEN + 1, slot.name, sizeof(slot.name));
        readUtf16LeAscii(d, OFF_PET1_NAME, FL_MAX_PET_NAME_LEN + 1, slot.pet1Name, sizeof(slot.pet1Name));
        readUtf16LeAscii(d, OFF_PET2_NAME, FL_MAX_PET_NAME_LEN + 1, slot.pet2Name, sizeof(slot.pet2Name));
        slot.level           = readU32LE(d + OFF_LEVEL);
        slot.pointsRemaining = readU32LE(d + OFF_POINTS_REM);
        slot.exp             = readU32LE(d + OFF_EXP);
        slot.bliss           = readU32LE(d + OFF_BLISS);
        slot.dosh            = readU32LE(d + OFF_DOSH);
        slot.playTimeSeconds = readU32LE(d + OFF_PLAYTIME);
        slot.currentLifeId   = readU32LE(d + OFF_CURRENT_LIFE);
        slot.maxHp           = readF32LE(d + OFF_MAX_HP);
        slot.maxSp           = readF32LE(d + OFF_MAX_SP);

        slot.startedLifeCount = 0;
        for (int lid = 0; lid < FL_LIFE_ENTRY_COUNT; lid++) {
            u32 entry = readU32LE(d + OFF_LIFE_TABLE + (size_t)lid * 4);
            if (entry != 0) {
                LifeProgress& lp = slot.startedLives[slot.startedLifeCount++];
                lp.lifeId  = (u32)lid;
                lp.stars   = entry & 0xFFFFFFu;
                lp.rank    = (u8)((entry >> 24) & 0xFFu);
                lp.started = (lp.rank > 0);
            }
        }
    }

    if (src.region != REGION_USA) {
        snprintf(outSummary.refusalReason, sizeof(outSummary.refusalReason),
                 "Region %s is not verified for editing yet (v1 supports US + Origin Island DLC only).",
                 flGetRegionCode(src.region));
    }

    outSummary.valid = true;
    return true;
}

bool flUpdateSlotCrcAndMirror(RawExtDataSet& raw, int slotIndex) {
    if (slotIndex < 0 || slotIndex >= FL_SLOT_COUNT) return false;
    if (raw.files[slotIndex].size() != FL_FSD_FILE_SIZE) return false;

    u32 crc = flComputeFsdCrc32(raw.files[slotIndex].data(), raw.files[slotIndex].size());
    writeU32LE(raw.files[slotIndex].data() + OFF_HEADER_CRC, crc);
    raw.files[slotIndex + FL_SLOT_COUNT] = raw.files[slotIndex];
    raw.present[slotIndex + FL_SLOT_COUNT] = true;
    return true;
}

bool flSetSlotDosh(RawExtDataSet& raw, int slotIndex, u32 newDosh) {
    if (slotIndex < 0 || slotIndex >= FL_SLOT_COUNT) return false;
    if (raw.files[slotIndex].size() != FL_FSD_FILE_SIZE) return false;
    if (readU32LE(raw.files[slotIndex].data() + OFF_SLOT_MAGIC) != FL_SLOT_MAGIC) return false;
    if (newDosh > FL_MAX_DOSH) newDosh = FL_MAX_DOSH;

    writeU32LE(raw.files[slotIndex].data() + OFF_DOSH, newDosh);
    return flUpdateSlotCrcAndMirror(raw, slotIndex);
}

bool flSetSlotExp(RawExtDataSet& raw, int slotIndex, u32 newExp) {
    if (slotIndex < 0 || slotIndex >= FL_SLOT_COUNT) return false;
    if (raw.files[slotIndex].size() != FL_FSD_FILE_SIZE) return false;
    if (readU32LE(raw.files[slotIndex].data() + OFF_SLOT_MAGIC) != FL_SLOT_MAGIC) return false;
    if (newExp > FL_MAX_EXP) newExp = FL_MAX_EXP;

    writeU32LE(raw.files[slotIndex].data() + OFF_EXP, newExp);
    return flUpdateSlotCrcAndMirror(raw, slotIndex);
}

bool flSetSlotLifeStars(RawExtDataSet& raw, int slotIndex, u32 lifeId, u32 newStars) {
    if (slotIndex < 0 || slotIndex >= FL_SLOT_COUNT) return false;
    if (lifeId >= (u32)FL_LIFE_ENTRY_COUNT) return false;
    if (raw.files[slotIndex].size() != FL_FSD_FILE_SIZE) return false;
    if (readU32LE(raw.files[slotIndex].data() + OFF_SLOT_MAGIC) != FL_SLOT_MAGIC) return false;

    u8* entryPtr = raw.files[slotIndex].data() + OFF_LIFE_TABLE + (size_t)lifeId * 4;
    u32 existing = readU32LE(entryPtr);
    u8 rank = (u8)((existing >> 24) & 0xFFu);
    // Strict v1 safety guard: never edit stars on an unstarted Life (rank == 0)
    if (rank == 0) return false;

    if (newStars > FL_MAX_LIFE_STARS) newStars = FL_MAX_LIFE_STARS;
    u32 updated = ((u32)rank << 24) | (newStars & 0xFFFFFFu);
    writeU32LE(entryPtr, updated);
    return flUpdateSlotCrcAndMirror(raw, slotIndex);
}

static bool writeUtf16LeAsciiFixed(u8* dst, int maxChars, const char* src) {
    if (!dst || !src || maxChars <= 0) return false;
    // Validate non-empty printable ASCII
    int len = 0;
    bool hasNonSpace = false;
    while (src[len] && len < maxChars) {
        unsigned char c = (unsigned char)src[len];
        if (c < 32 || c >= 127) return false;
        if (c != ' ') hasNonSpace = true;
        len++;
    }
    if (len == 0 || !hasNonSpace) return false;

    // Zero-fill entire slot including null terminator (maxChars + 1 u16s)
    memset(dst, 0, (size_t)(maxChars + 1) * 2);
    for (int i = 0; i < len; i++) {
        writeU16LE(dst + (size_t)i * 2, (u16)(unsigned char)src[i]);
    }
    return true;
}

bool flSetSlotName(RawExtDataSet& raw, int slotIndex, const char* newName) {
    if (slotIndex < 0 || slotIndex >= FL_SLOT_COUNT) return false;
    if (raw.files[slotIndex].size() != FL_FSD_FILE_SIZE) return false;
    if (readU32LE(raw.files[slotIndex].data() + OFF_SLOT_MAGIC) != FL_SLOT_MAGIC) return false;

    if (!writeUtf16LeAsciiFixed(raw.files[slotIndex].data() + OFF_CHAR_NAME,
                                FL_MAX_CHAR_NAME_LEN, newName)) {
        return false;
    }
    return flUpdateSlotCrcAndMirror(raw, slotIndex);
}

bool flSetSlotGender(RawExtDataSet& raw, int slotIndex, u8 newGender) {
    if (slotIndex < 0 || slotIndex >= FL_SLOT_COUNT) return false;
    if (newGender != 1u && newGender != 2u) return false;
    if (raw.files[slotIndex].size() != FL_FSD_FILE_SIZE) return false;
    if (readU32LE(raw.files[slotIndex].data() + OFF_SLOT_MAGIC) != FL_SLOT_MAGIC) return false;

    raw.files[slotIndex][OFF_GENDER] = newGender;
    return flUpdateSlotCrcAndMirror(raw, slotIndex);
}

bool flSetSlotPetName(RawExtDataSet& raw, int slotIndex, int petIndex, const char* newName) {
    if (slotIndex < 0 || slotIndex >= FL_SLOT_COUNT) return false;
    if (petIndex != 0 && petIndex != 1) return false;
    if (raw.files[slotIndex].size() != FL_FSD_FILE_SIZE) return false;
    if (readU32LE(raw.files[slotIndex].data() + OFF_SLOT_MAGIC) != FL_SLOT_MAGIC) return false;

    size_t off = (petIndex == 0) ? OFF_PET1_NAME : OFF_PET2_NAME;
    // Strict guard: only rename an already-adopted pet
    if (readU16LE(raw.files[slotIndex].data() + off) == 0) return false;

    if (!writeUtf16LeAsciiFixed(raw.files[slotIndex].data() + off,
                                FL_MAX_PET_NAME_LEN, newName)) {
        return false;
    }
    return flUpdateSlotCrcAndMirror(raw, slotIndex);
}
