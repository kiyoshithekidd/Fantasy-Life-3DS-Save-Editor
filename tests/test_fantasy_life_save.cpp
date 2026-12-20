#include "fantasy_life_save.h"
#include "fantasy_life_tables.h"
#include "save_backend.h"
#include "ui_shell.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void putU32LE(std::vector<u8>& buf, size_t off, u32 v) {
    buf[off + 0] = (u8)(v & 0xFFu);
    buf[off + 1] = (u8)((v >> 8) & 0xFFu);
    buf[off + 2] = (u8)((v >> 16) & 0xFFu);
    buf[off + 3] = (u8)((v >> 24) & 0xFFu);
}

static void putUtf16Ascii(std::vector<u8>& buf, size_t off, const char* s) {
    size_t i = 0;
    for (; s[i]; i++) {
        buf[off + i * 2]     = (u8)s[i];
        buf[off + i * 2 + 1] = 0;
    }
    buf[off + i * 2]     = 0;
    buf[off + i * 2 + 1] = 0;
}

static RawExtDataSet makeSyntheticExtData() {
    RawExtDataSet raw;
    raw.loaded = true;
    for (int s = 0; s < FL_SLOT_COUNT; s++) {
        raw.present[s] = true;
        raw.files[s].assign(FL_FSD_FILE_SIZE, 0);
        putU32LE(raw.files[s], 0x04, FL_FSD_PAYLOAD_LEN);
        putU32LE(raw.files[s], 0x08, FL_FSD_PAYLOAD_LEN);
        if (s == 0) {
            putU32LE(raw.files[s], 0x10, FL_SLOT_MAGIC);
            putU32LE(raw.files[s], 0x18, 56u);
            putU32LE(raw.files[s], 0x1FAAC, 400u);
            raw.files[s][0x1FAB7] = 1u; // Male
            putU32LE(raw.files[s], 0x1FC58 + 17 * 4, (4u << 24) | 2590u); // Wizard Adept
            putUtf16Ascii(raw.files[s], 0x1FCAC, "Yoshi");
            putU32LE(raw.files[s], 0x1FCBC, 99u);
            putU32LE(raw.files[s], 0x1FCC0, 232u);
            putU32LE(raw.files[s], 0x1FCC4, 907970u);
            putU32LE(raw.files[s], 0x1FCC8, 6540u);
            putU32LE(raw.files[s], 0x1FCCC, 9970687u);
            putU32LE(raw.files[s], 0x1FCD0, 28739u);
            putU32LE(raw.files[s], 0x1FCD8, 17u); // Wizard
            putUtf16Ascii(raw.files[s], 0x2FFEE, "Murphy");
            putUtf16Ascii(raw.files[s], 0x30000, "Charlie");
        }
        assert(flUpdateSlotCrcAndMirror(raw, s));
    }
    return raw;
}

static void testSyntheticRoundTripAndGuards() {
    RawExtDataSet raw = makeSyntheticExtData();
    SaveSourceInfo src;
    src.type = SOURCE_EXTDATA_LIVE;
    src.region = REGION_USA;
    src.extdataId = FL_EXTDATA_ID_USA;

    FantasyLifeSaveSummary sum;
    assert(flParseExtDataSet(raw, src, sum));
    assert(sum.valid && sum.editableRegion);
    assert(sum.occupiedSlotCount == 1);
    assert(strcmp(sum.slots[0].name, "Yoshi") == 0);
    assert(sum.slots[0].dosh == 9970687u);
    assert(sum.slots[0].currentLifeId == 17u);
    assert(sum.slots[0].startedLifeCount == 1);
    assert(sum.slots[0].startedLives[0].stars == 2590u);

    // Corrupt 1 byte -> must fail CRC
    RawExtDataSet bad = raw;
    bad.files[0][0x1FCCC] ^= 0x01u;
    FantasyLifeSaveSummary badSum;
    assert(!flParseExtDataSet(bad, src, badSum));
    assert(!badSum.valid);

    // Dosh cap & mirror update
    RawExtDataSet ed = raw;
    assert(flSetSlotDosh(ed, 0, 999999999u));
    FantasyLifeSaveSummary edSum;
    assert(flParseExtDataSet(ed, src, edSum));
    assert(edSum.slots[0].dosh == FL_MAX_DOSH);
    assert(edSum.slots[0].crcOk && edSum.slots[0].mirrorMatches);

    // Unstarted Life guard (Paladin id=9 is rank 0 -> must refuse)
    assert(!flSetSlotLifeStars(ed, 0, 9u, 5000u));

    // Started Life (Wizard id=17) -> allowed
    assert(flSetSlotLifeStars(ed, 0, 17u, 12345u));
    assert(flParseExtDataSet(ed, src, edSum));
    assert(edSum.slots[0].startedLives[0].stars == 12345u);
    assert(edSum.slots[0].crcOk && edSum.slots[0].mirrorMatches);

    printf("[PASS] testSyntheticRoundTripAndGuards\n");
}

static void testRealLocalDumpsIfPresent() {
    RawExtDataSet raw;
    if (!loadRawExtDataFromDir("20261220-ambcook", raw)) {
        printf("[SKIP] testRealLocalDumpsIfPresent (local dumps not present in CI)\n");
        return;
    }

    SaveSourceInfo src;
    src.type = SOURCE_CHECKPOINT_FOLDER;
    src.region = REGION_USA;
    src.extdataId = FL_EXTDATA_ID_USA;

    FantasyLifeSaveSummary sum;
    assert(flParseExtDataSet(raw, src, sum));
    assert(sum.occupiedSlotCount == 2);
    assert(strcmp(sum.slots[0].name, "Yoshi") == 0);
    assert(sum.slots[0].currentLifeId == 13u);
    assert(strcmp(sum.slots[1].name, "Amber") == 0);
    assert(sum.slots[1].currentLifeId == 9u);
    assert(sum.slots[1].gender == 2u);
    printf("[PASS] testRealLocalDumpsIfPresent\n");
}

int main() {
    testSyntheticRoundTripAndGuards();
    testRealLocalDumpsIfPresent();
    printf("ALL FANTASY LIFE HOST TESTS PASSED.\n");
    return 0;
}
