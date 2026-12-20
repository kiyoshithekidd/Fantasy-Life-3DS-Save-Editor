#include "backup_manager.h"
#include "fantasy_life_save.h"
#include "fantasy_life_tables.h"
#include "save_backend.h"
#include "sha256.h"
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

    // EXP cap & mirror update
    assert(flSetSlotExp(ed, 0, 999999999u));
    assert(flParseExtDataSet(ed, src, edSum));
    assert(edSum.slots[0].exp == FL_MAX_EXP);
    assert(edSum.slots[0].crcOk && edSum.slots[0].mirrorMatches);

    // Empty slot guard (slot 1 is empty -> must refuse all edits)
    assert(!flSetSlotDosh(ed, 1, 500u));
    assert(!flSetSlotExp(ed, 1, 500u));
    assert(!flSetSlotLifeStars(ed, 1, 17u, 500u));

    // Unstarted Life guard (Paladin id=9 is rank 0 -> must refuse)
    assert(!flSetSlotLifeStars(ed, 0, 9u, 5000u));

    // Started Life (Wizard id=17) -> allowed
    assert(flSetSlotLifeStars(ed, 0, 17u, 12345u));
    assert(flParseExtDataSet(ed, src, edSum));
    assert(edSum.slots[0].startedLives[0].stars == 12345u);
    assert(edSum.slots[0].crcOk && edSum.slots[0].mirrorMatches);

    // M4 Identity edits: Name, Gender, Pet Names + safety guards
    assert(!flSetSlotName(ed, 0, ""));
    assert(!flSetSlotName(ed, 0, "   "));
    assert(flSetSlotName(ed, 0, "Link"));
    assert(flSetSlotGender(ed, 0, 2u));
    assert(!flSetSlotGender(ed, 0, 3u)); // invalid gender refused
    assert(flSetSlotPetName(ed, 0, 0, "Biscuit"));
    assert(flSetSlotPetName(ed, 0, 1, "Mochi"));
    assert(flParseExtDataSet(ed, src, edSum));
    assert(strcmp(edSum.slots[0].name, "Link") == 0);
    assert(edSum.slots[0].level == 99u); // verify name write didn't touch OFF_LEVEL at 0x1FCBC
    assert(edSum.slots[0].gender == 2u);
    assert(strcmp(edSum.slots[0].pet1Name, "Biscuit") == 0);
    assert(strcmp(edSum.slots[0].pet2Name, "Mochi") == 0);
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

static void testBackupVerifyAndRestore() {
    RawExtDataSet orig = makeSyntheticExtData();
    FlStoragePaths paths = makeFlPaths("build/test_fl_storage");

    SaveSourceInfo target;
    target.type = SOURCE_TEST_FOLDER;
    target.region = REGION_USA;
    target.extdataId = FL_EXTDATA_ID_USA;
    snprintf(target.label, sizeof(target.label), "Test Target");
    snprintf(target.dirPath, sizeof(target.dirPath), "build/test_fl_target");

    // 1. Create backup of original save
    FlBackupRecord bkpRec;
    std::string err;
    assert(createFullExtDataBackup(paths, target, orig, "manual", bkpRec, err));
    assert(bkpRec.complete);

    // 2. Verify backup list & integrity
    std::vector<FlBackupRecord> list;
    listExtDataBackups(paths, REGION_USA, list);
    assert(!list.empty());
    RawExtDataSet verified;
    assert(verifyBackupSet(bkpRec, verified, err));

    // 3. Modify target save in place (Dosh = 1234) and write it to target dir
    RawExtDataSet modified = orig;
    assert(flSetSlotDosh(modified, 0, 1234u));
    char modSha[FL_FILE_COUNT][65];
    computeExtDataSha256(modified, modSha);
    assert(writeRawExtDataSet(target, modified, modSha, err));

    // 4. Restore original backup -> must create a pre-restore snapshot & restore Dosh = 9970687
    FlOpResult rst = restoreFullExtDataBackup(paths, target, modified, bkpRec);
    assert(rst.ok);

    RawExtDataSet reloaded;
    assert(loadRawExtDataFromDir(target.dirPath, reloaded));
    FantasyLifeSaveSummary sum;
    assert(flParseExtDataSet(reloaded, target, sum));
    assert(sum.slots[0].dosh == 9970687u);

    // 5. Ensure pre-restore snapshot was created and not deleted
    listExtDataBackups(paths, REGION_USA, list);
    bool foundPreRestore = false;
    for (size_t i = 0; i < list.size(); i++) {
        if (list[i].isPreRestore) foundPreRestore = true;
    }
    assert(foundPreRestore);

    // 6. Corrupt 1 byte in backup -> verifyBackupSet must fail and restore must refuse
    std::string f0 = bkpRec.fullPath + "/fl_ext0.fsd";
    FILE* f = fopen(f0.c_str(), "r+b");
    assert(f != nullptr);
    assert(fseek(f, 0x1FCCC, SEEK_SET) == 0);
    unsigned char ch = 0;
    assert(fread(&ch, 1, 1, f) == 1);
    ch ^= 0xFFu;
    assert(fseek(f, 0x1FCCC, SEEK_SET) == 0);
    assert(fwrite(&ch, 1, 1, f) == 1);
    fclose(f);

    assert(!verifyBackupSet(bkpRec, verified, err));
    FlOpResult badRst = restoreFullExtDataBackup(paths, target, reloaded, bkpRec);
    assert(!badRst.ok);

    printf("[PASS] testBackupVerifyAndRestore\n");
}

int main() {
    testSyntheticRoundTripAndGuards();
    testBackupVerifyAndRestore();
    testRealLocalDumpsIfPresent();
    printf("ALL FANTASY LIFE HOST TESTS PASSED.\n");
    return 0;
}
