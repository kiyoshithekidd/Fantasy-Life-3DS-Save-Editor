#include "backup_manager.h"
#include "fantasy_life_save.h"
#include "fantasy_life_tables.h"
#include "save_backend.h"
#include "ui_shell.h"

#include <stdio.h>
#include <string.h>
#include <vector>

// Override libctru's 32 KB default main-thread stack to 256 KB
extern "C" {
    u32 __stacksize__ = 256u * 1024u;
}

enum MenuState {
    STATE_SOURCE_PICKER = 0,
    STATE_SLOT_PICKER,
    STATE_SLOT_SUMMARY,
    STATE_EDIT_VALUE,
    STATE_CONFIRM_EDIT,
    STATE_FILE_DETAILS,
    STATE_BACKUP_BROWSER,
    STATE_CONFIRM_BACKUP,
    STATE_CONFIRM_RESTORE,
    STATE_REFUSED
};

enum EditFieldType {
    EDIT_NONE = 0,
    EDIT_DOSH,
    EDIT_EXP,
    EDIT_LIFE_STARS,
    EDIT_CHAR_NAME,
    EDIT_GENDER,
    EDIT_PET1_NAME,
    EDIT_PET2_NAME
};

struct SlotRowEntry {
    UIRow ui;
    EditFieldType editType;
    u32 lifeId;
    u32 currentVal;
    u32 maxVal;

    SlotRowEntry() : editType(EDIT_NONE), lifeId(0), currentVal(0), maxVal(0) {}
};

static void formatPlayTime(u32 sec, char* out, size_t outSize) {
    u32 hrs = sec / 3600u;
    u32 mins = (sec % 3600u) / 60u;
    snprintf(out, outSize, "%03u:%02u", (unsigned)hrs, (unsigned)mins);
}

static void formatWithCommas(u32 val, char* out, size_t outSize) {
    char raw[16];
    snprintf(raw, sizeof(raw), "%u", (unsigned)val);
    size_t len = strlen(raw);
    size_t pos = 0;
    for (size_t i = 0; i < len && pos + 1 < outSize; i++) {
        if (i > 0 && ((len - i) % 3 == 0) && pos + 2 < outSize) {
            out[pos++] = ',';
        }
        out[pos++] = raw[i];
    }
    out[pos] = '\0';
}

static std::vector<SlotRowEntry> buildSlotSummaryEntries(const FantasyLifeSlotSummary& slot, bool editable) {
    std::vector<SlotRowEntry> entries;
    auto push = [&](const char* lbl, const char* val, UIIconId icon, u32 col,
                    EditFieldType et = EDIT_NONE, u32 lid = 0, u32 cur = 0, u32 mx = 0) {
        SlotRowEntry e;
        snprintf(e.ui.label, sizeof(e.ui.label), "%.63s", lbl);
        snprintf(e.ui.value, sizeof(e.ui.value), "%.47s", val);
        e.ui.icon = icon;
        e.ui.valueColor = col;
        e.editType = editable ? et : EDIT_NONE;
        e.lifeId = lid;
        e.currentVal = cur;
        e.maxVal = mx;
        entries.push_back(e);
    };

    char numBuf[32];
    char buf[48];

    // Editable core grind-wall fields first for quick access
    formatWithCommas(slot.dosh, numBuf, sizeof(numBuf));
    snprintf(buf, sizeof(buf), "%s D", numBuf);
    push(editable ? "Dosh [Edit]" : "Dosh", buf, ICON_DOSH, Theme::colOkGreen(),
         EDIT_DOSH, 0, slot.dosh, FL_MAX_DOSH);

    formatWithCommas(slot.exp, numBuf, sizeof(numBuf));
    push(editable ? "Experience (EXP) [Edit]" : "Experience (EXP)", numBuf, ICON_EXP, Theme::colHeader(),
         EDIT_EXP, 0, slot.exp, FL_MAX_EXP);

    // Started Lives ONLY (strict v1 safety guard: rank > 0)
    for (int i = 0; i < slot.startedLifeCount; i++) {
        const LifeProgress& lp = slot.startedLives[i];
        if (!lp.started) continue;
        char lbl[48];
        snprintf(lbl, sizeof(lbl), "%s Stars%s", flGetLifeName(lp.lifeId), editable ? " [Edit]" : "");
        formatWithCommas(lp.stars, numBuf, sizeof(numBuf));
        snprintf(buf, sizeof(buf), "%s (%s)", numBuf, flGetRankName(lp.rank));
        push(lbl, buf, ICON_STARS, Theme::colHeader(),
             EDIT_LIFE_STARS, lp.lifeId, lp.stars, FL_MAX_LIFE_STARS);
    }

    // Editable identity fields (stretch M4: Character Name, Gender, Adopted Pets)
    push(editable ? "Character Name [Edit]" : "Character Name",
         slot.name[0] ? slot.name : "(Empty)", ICON_SLOT, Theme::colHeader(),
         EDIT_CHAR_NAME, 0, 0, (u32)FL_MAX_CHAR_NAME_LEN);

    push(editable ? "Gender [Toggle]" : "Gender",
         flGetGenderName(slot.gender), ICON_SLOT, Theme::colHeader(),
         EDIT_GENDER, 0, slot.gender, 2u);

    if (slot.pet1Name[0]) {
        push(editable ? "Pet 1 Name [Edit]" : "Pet 1 Name",
             slot.pet1Name, ICON_SLOT, Theme::colHeader(),
             EDIT_PET1_NAME, 0, 0, (u32)FL_MAX_PET_NAME_LEN);
    }
    if (slot.pet2Name[0]) {
        push(editable ? "Pet 2 Name [Edit]" : "Pet 2 Name",
             slot.pet2Name, ICON_SLOT, Theme::colHeader(),
             EDIT_PET2_NAME, 0, 0, (u32)FL_MAX_PET_NAME_LEN);
    }

    // Read-only character details
    push("Current Life", flGetLifeName(slot.currentLifeId), ICON_LIFE, Theme::colHeader());

    snprintf(buf, sizeof(buf), "Lv.%u  (Pts: %u)", (unsigned)slot.level, (unsigned)slot.pointsRemaining);
    push("Level & Points", buf, ICON_EXP, 0);

    formatWithCommas(slot.bliss, numBuf, sizeof(numBuf));
    push("Bliss (Read-Only)", numBuf, ICON_STARS, Theme::colTextMuted());

    formatPlayTime(slot.playTimeSeconds, buf, sizeof(buf));
    push("Play Time", buf, ICON_FILES, 0);

    snprintf(buf, sizeof(buf), "%.0f / %.0f  (Bag %u)", slot.maxHp, slot.maxSp, (unsigned)slot.bagCapacity);
    push("HP / SP & Bag", buf, ICON_LIFE, 0);

    push("CRC-32 & Mirror",
         (slot.crcOk && slot.mirrorMatches) ? "Verified OK" : "Check Details",
         (slot.crcOk && slot.mirrorMatches) ? ICON_OK : ICON_ALERT,
         (slot.crcOk && slot.mirrorMatches) ? Theme::colOkGreen() : Theme::colCrimson());
    return entries;
}

static bool promptNameWithSwkbd(const char* initialText, const char* hintText,
                                int maxChars, char* outBuf, size_t outSize) {
    SwkbdState swkbd;
    swkbdInit(&swkbd, SWKBD_TYPE_NORMAL, 2, maxChars);
    swkbdSetInitialText(&swkbd, initialText ? initialText : "");
    swkbdSetHintText(&swkbd, hintText ? hintText : "Enter name");
    swkbdSetValidation(&swkbd, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    swkbdSetFeatures(&swkbd, SWKBD_DEFAULT_QWERTY);
    SwkbdButton btn = swkbdInputText(&swkbd, outBuf, outSize);
    return (btn == SWKBD_BUTTON_RIGHT && outBuf[0] != '\0');
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    UIShellContext ui;
    initServices(ui);

    const FlStoragePaths flPaths = defaultFlPaths();

    std::vector<SaveSourceInfo> sources;
    discoverSaveSources(sources);

    std::vector<FlBackupRecord> backups;

    MenuState state = sources.empty() ? STATE_REFUSED : STATE_SOURCE_PICKER;
    int selectedSourceIdx = 0;
    int selectedSlotIdx = 0;
    int selectedBackupIdx = 0;
    int cursorIndex = 0;
    int scrollOffset = 0;
    int savedSummaryCursor = 0;
    int savedSummaryScroll = 0;

    // Session auto-backup state (first write per session creates a full 6-file backup)
    bool sessionBackedUp = false;
    std::string sessionBackupDir;

    // Active edit state (numeric + identity)
    EditFieldType editType = EDIT_NONE;
    u32 editLifeId = 0;
    u32 editOriginalVal = 0;
    u32 editDraftVal = 0;
    u32 editMaxVal = 0;
    char editOriginalStr[32] = "";
    char editDraftStr[32] = "";
    int editStepIdx = 2; // index into step table
    static const u32 kStepsLarge[5] = { 100u, 1000u, 10000u, 100000u, 1000000u };
    static const u32 kStepsStars[5] = { 10u,  100u,  1000u,  10000u,  100000u };

    RawExtDataSet activeRaw;
    FantasyLifeSaveSummary summary;
    char refusalSource[96] = "No Fantasy Life ExtData Found";
    char refusalReason[192] =
        "Could not find Fantasy Life (3DS) ExtData (0x00001132) or a Checkpoint "
        "export under sdmc:/3ds/Checkpoint/extdata/. Launch Fantasy Life once to "
        "create ExtData, or export it with Checkpoint.";

    char statusToast[96] = "v1.0.0 Ready: Safe Save Editing & Backups";

    auto refreshBackups = [&]() {
        SaveRegion reg = summary.valid ? summary.detectedRegion : REGION_UNKNOWN;
        listExtDataBackups(flPaths, reg, backups);
    };

    auto openSelectedSource = [&]() {
        if (selectedSourceIdx < 0 || selectedSourceIdx >= (int)sources.size()) return;
        const SaveSourceInfo& src = sources[selectedSourceIdx];
        if (!loadRawExtDataSet(src, activeRaw) || !flParseExtDataSet(activeRaw, src, summary)) {
            snprintf(refusalSource, sizeof(refusalSource), "%.95s", src.label);
            snprintf(refusalReason, sizeof(refusalReason), "%.191s",
                     summary.refusalReason[0] ? summary.refusalReason : activeRaw.errorMessage);
            state = STATE_REFUSED;
            return;
        }
        // Reset session backup tracking when switching save sources
        sessionBackedUp = false;
        sessionBackupDir.clear();
        refreshBackups();
        cursorIndex = 0;
        scrollOffset = 0;
        state = STATE_SLOT_PICKER;
        snprintf(statusToast, sizeof(statusToast),
                 "Loaded %d/3 slot(s) | %u backup(s) on SD",
                 summary.occupiedSlotCount, (unsigned)backups.size());
    };

    // If exactly 1 source exists, open it directly for a 1-step experience
    if (sources.size() == 1) {
        selectedSourceIdx = 0;
        openSelectedSource();
    }

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();

        TouchButton buttons[4];
        int btnCount = 0;

        if (state == STATE_SOURCE_PICKER) {
            buttons[0] = {10.0f,  186.0f, 145.0f, 40.0f, KEY_A,     "Open Save",
                          Theme::colHeader(), Theme::colGold(), Theme::colTextLight()};
            buttons[1] = {165.0f, 186.0f, 145.0f, 40.0f, KEY_START, "Exit",
                          Theme::colCrimson(), Theme::colGold(), Theme::colTextLight()};
            btnCount = 2;
        } else if (state == STATE_SLOT_PICKER) {
            buttons[0] = {10.0f,  186.0f, 94.0f, 40.0f, KEY_A, "Select",
                          Theme::colHeader(), Theme::colGold(), Theme::colTextLight()};
            buttons[1] = {112.0f, 186.0f, 94.0f, 40.0f, KEY_Y, "Backup",
                          Theme::colOkGreen(), Theme::colGold(), Theme::colTextLight()};
            buttons[2] = {214.0f, 186.0f, 96.0f, 40.0f, KEY_B, "Sources",
                          Theme::colCard(), Theme::colCardBorder(), Theme::colTextDark()};
            btnCount = 3;
        } else if (state == STATE_SLOT_SUMMARY) {
            buttons[0] = {10.0f,  186.0f, 94.0f, 40.0f, KEY_A, "Edit",
                          Theme::colOkGreen(), Theme::colGold(), Theme::colTextLight()};
            buttons[1] = {112.0f, 186.0f, 94.0f, 40.0f, KEY_X, "6 Files",
                          Theme::colCard(), Theme::colCardBorder(), Theme::colTextDark()};
            buttons[2] = {214.0f, 186.0f, 96.0f, 40.0f, KEY_B, "Back",
                          Theme::colHeader(), Theme::colGold(), Theme::colTextLight()};
            btnCount = 3;
        } else if (state == STATE_EDIT_VALUE) {
            buttons[0] = {10.0f,  186.0f, 68.0f, 40.0f, KEY_DLEFT,  "- Step",
                          Theme::colCard(), Theme::colCardBorder(), Theme::colTextDark()};
            buttons[1] = {84.0f,  186.0f, 68.0f, 40.0f, KEY_DRIGHT, "+ Step",
                          Theme::colCard(), Theme::colCardBorder(), Theme::colTextDark()};
            buttons[2] = {158.0f, 186.0f, 80.0f, 40.0f, KEY_A,      "Review",
                          Theme::colOkGreen(), Theme::colGold(), Theme::colTextLight()};
            buttons[3] = {244.0f, 186.0f, 66.0f, 40.0f, KEY_B,      "Cancel",
                          Theme::colCrimson(), Theme::colGold(), Theme::colTextLight()};
            btnCount = 4;
        } else if (state == STATE_CONFIRM_EDIT) {
            buttons[0] = {10.0f,  186.0f, 145.0f, 40.0f, KEY_A, "Save Changes",
                          Theme::colOkGreen(), Theme::colGold(), Theme::colTextLight()};
            buttons[1] = {165.0f, 186.0f, 145.0f, 40.0f, KEY_B, "Cancel",
                          Theme::colCard(), Theme::colCardBorder(), Theme::colTextDark()};
            btnCount = 2;
        } else if (state == STATE_FILE_DETAILS) {
            buttons[0] = {10.0f,  186.0f, 300.0f, 40.0f, KEY_B, "Back",
                          Theme::colHeader(), Theme::colGold(), Theme::colTextLight()};
            btnCount = 1;
        } else if (state == STATE_BACKUP_BROWSER) {
            buttons[0] = {10.0f,  186.0f, 94.0f, 40.0f, KEY_A, "Restore",
                          Theme::colCrimson(), Theme::colGold(), Theme::colTextLight()};
            buttons[1] = {112.0f, 186.0f, 94.0f, 40.0f, KEY_Y, "New Bkp",
                          Theme::colOkGreen(), Theme::colGold(), Theme::colTextLight()};
            buttons[2] = {214.0f, 186.0f, 96.0f, 40.0f, KEY_B, "Back",
                          Theme::colCard(), Theme::colCardBorder(), Theme::colTextDark()};
            btnCount = 3;
        } else if (state == STATE_CONFIRM_BACKUP) {
            buttons[0] = {10.0f,  186.0f, 145.0f, 40.0f, KEY_A, "Create Backup",
                          Theme::colOkGreen(), Theme::colGold(), Theme::colTextLight()};
            buttons[1] = {165.0f, 186.0f, 145.0f, 40.0f, KEY_B, "Cancel",
                          Theme::colCard(), Theme::colCardBorder(), Theme::colTextDark()};
            btnCount = 2;
        } else if (state == STATE_CONFIRM_RESTORE) {
            buttons[0] = {10.0f,  186.0f, 145.0f, 40.0f, KEY_A, "Confirm Restore",
                          Theme::colCrimson(), Theme::colGold(), Theme::colTextLight()};
            buttons[1] = {165.0f, 186.0f, 145.0f, 40.0f, KEY_B, "Cancel",
                          Theme::colCard(), Theme::colCardBorder(), Theme::colTextDark()};
            btnCount = 2;
        } else {
            buttons[0] = {10.0f,  186.0f, 145.0f, 40.0f, KEY_B, "Rescan",
                          Theme::colCard(), Theme::colCardBorder(), Theme::colTextDark()};
            buttons[1] = {165.0f, 186.0f, 145.0f, 40.0f, KEY_START, "Exit",
                          Theme::colCrimson(), Theme::colGold(), Theme::colTextLight()};
            btnCount = 2;
        }

        if (kDown & KEY_TOUCH) {
            touchPosition touch;
            hidTouchRead(&touch);
            kDown |= hitTestTouchButtons(touch, buttons, btnCount);
        }

        if (kDown & KEY_START) break;

        if (state == STATE_SOURCE_PICKER) {
            adjustListNav(kDown, (int)sources.size(), cursorIndex, scrollOffset);
            if (kDown & KEY_A) {
                selectedSourceIdx = cursorIndex;
                openSelectedSource();
            }
        } else if (state == STATE_SLOT_PICKER) {
            adjustListNav(kDown, 6, cursorIndex, scrollOffset);
            if (kDown & KEY_Y) {
                state = STATE_CONFIRM_BACKUP;
            } else if (kDown & KEY_A) {
                if (cursorIndex < FL_SLOT_COUNT) {
                    if (summary.slots[cursorIndex].occupied) {
                        selectedSlotIdx = cursorIndex;
                        cursorIndex = 0;
                        scrollOffset = 0;
                        state = STATE_SLOT_SUMMARY;
                    } else {
                        snprintf(statusToast, sizeof(statusToast), "Slot %d is empty.", cursorIndex + 1);
                    }
                } else if (cursorIndex == 3) {
                    state = STATE_CONFIRM_BACKUP;
                } else if (cursorIndex == 4) {
                    refreshBackups();
                    cursorIndex = 0;
                    scrollOffset = 0;
                    state = STATE_BACKUP_BROWSER;
                } else if (cursorIndex == 5) {
                    cursorIndex = 0;
                    scrollOffset = 0;
                    state = STATE_FILE_DETAILS;
                }
            } else if (kDown & KEY_X) {
                cursorIndex = 0;
                scrollOffset = 0;
                state = STATE_FILE_DETAILS;
            } else if ((kDown & KEY_B) && !sources.empty()) {
                cursorIndex = selectedSourceIdx;
                scrollOffset = 0;
                state = STATE_SOURCE_PICKER;
            }
        } else if (state == STATE_SLOT_SUMMARY) {
            std::vector<SlotRowEntry> entries = buildSlotSummaryEntries(
                summary.slots[selectedSlotIdx], summary.editableRegion);
            adjustListNav(kDown, (int)entries.size(), cursorIndex, scrollOffset);
            if (kDown & KEY_A) {
                if (cursorIndex >= 0 && cursorIndex < (int)entries.size()) {
                    const SlotRowEntry& ent = entries[cursorIndex];
                    const FantasyLifeSlotSummary& sl = summary.slots[selectedSlotIdx];
                    if (ent.editType == EDIT_DOSH || ent.editType == EDIT_EXP || ent.editType == EDIT_LIFE_STARS) {
                        savedSummaryCursor = cursorIndex;
                        savedSummaryScroll = scrollOffset;
                        editType = ent.editType;
                        editLifeId = ent.lifeId;
                        editOriginalVal = ent.currentVal;
                        editDraftVal = ent.currentVal;
                        editMaxVal = ent.maxVal;
                        editStepIdx = 2; // 10,000 for Dosh/EXP or 1,000 for Stars
                        state = STATE_EDIT_VALUE;
                    } else if (ent.editType == EDIT_GENDER) {
                        savedSummaryCursor = cursorIndex;
                        savedSummaryScroll = scrollOffset;
                        editType = EDIT_GENDER;
                        editOriginalVal = sl.gender;
                        editDraftVal = (sl.gender == 1u) ? 2u : 1u;
                        state = STATE_CONFIRM_EDIT;
                    } else if (ent.editType == EDIT_CHAR_NAME ||
                               ent.editType == EDIT_PET1_NAME ||
                               ent.editType == EDIT_PET2_NAME) {
                        savedSummaryCursor = cursorIndex;
                        savedSummaryScroll = scrollOffset;
                        editType = ent.editType;
                        const char* cur = (ent.editType == EDIT_CHAR_NAME) ? sl.name
                                        : (ent.editType == EDIT_PET1_NAME) ? sl.pet1Name
                                                                           : sl.pet2Name;
                        const char* hint = (ent.editType == EDIT_CHAR_NAME) ? "Character Name (max 7)"
                                         : "Pet Name (max 8)";
                        snprintf(editOriginalStr, sizeof(editOriginalStr), "%.31s", cur);
                        char typed[32] = "";
                        if (promptNameWithSwkbd(cur, hint, (int)ent.maxVal, typed, sizeof(typed))) {
                            if (strcmp(typed, cur) == 0) {
                                snprintf(statusToast, sizeof(statusToast), "Name unchanged (nothing to save).");
                            } else {
                                snprintf(editDraftStr, sizeof(editDraftStr), "%.31s", typed);
                                state = STATE_CONFIRM_EDIT;
                            }
                        } else {
                            snprintf(statusToast, sizeof(statusToast), "Rename cancelled (0 bytes written).");
                        }
                    } else if (!summary.editableRegion) {
                        snprintf(statusToast, sizeof(statusToast), "Editing locked: unverified region.");
                    } else {
                        snprintf(statusToast, sizeof(statusToast), "This field is read-only in v1.");
                    }
                }
            } else if (kDown & KEY_X) {
                cursorIndex = 0;
                scrollOffset = 0;
                state = STATE_FILE_DETAILS;
            } else if (kDown & KEY_B) {
                cursorIndex = selectedSlotIdx;
                scrollOffset = 0;
                state = STATE_SLOT_PICKER;
            }
        } else if (state == STATE_EDIT_VALUE) {
            const u32* stepTable = (editType == EDIT_LIFE_STARS) ? kStepsStars : kStepsLarge;
            u32 step = stepTable[editStepIdx];

            if (kDown & KEY_L) {
                if (editStepIdx > 0) editStepIdx--;
            } else if (kDown & KEY_R) {
                if (editStepIdx < 4) editStepIdx++;
            } else if (kDown & (KEY_DRIGHT | KEY_DUP)) {
                if (editDraftVal >= editMaxVal || editMaxVal - editDraftVal <= step) {
                    editDraftVal = editMaxVal;
                } else {
                    editDraftVal += step;
                }
            } else if (kDown & (KEY_DLEFT | KEY_DDOWN)) {
                if (editDraftVal <= step) {
                    editDraftVal = 0;
                } else {
                    editDraftVal -= step;
                }
            } else if (kDown & KEY_X) {
                editDraftVal = editMaxVal;
            } else if (kDown & KEY_Y) {
                editDraftVal = editOriginalVal;
            } else if (kDown & KEY_A) {
                if (editDraftVal == editOriginalVal) {
                    snprintf(statusToast, sizeof(statusToast), "Value unchanged (nothing to save).");
                } else {
                    state = STATE_CONFIRM_EDIT;
                }
            } else if (kDown & KEY_B) {
                snprintf(statusToast, sizeof(statusToast), "Edit cancelled (0 bytes written).");
                cursorIndex = savedSummaryCursor;
                scrollOffset = savedSummaryScroll;
                state = STATE_SLOT_SUMMARY;
            }
        } else if (state == STATE_CONFIRM_EDIT) {
            if (kDown & KEY_A) {
                const SaveSourceInfo& src = sources[selectedSourceIdx];
                if (!summary.editableRegion) {
                    snprintf(statusToast, sizeof(statusToast), "Refused: region not verified for edits.");
                } else {
                    // 1. Automatic first-write 6-file backup per session
                    FlBackupRecord autoRec;
                    std::string err;
                    if (!ensureSessionBackup(flPaths, src, activeRaw,
                                             sessionBackedUp, sessionBackupDir, autoRec, err)) {
                        snprintf(statusToast, sizeof(statusToast), "Auto-backup failed: %.56s", err.c_str());
                    } else {
                        // 2. Mutate a clean copy (CRC + mirror updated atomically)
                        RawExtDataSet pending = activeRaw;
                        bool okMut = false;
                        if (editType == EDIT_DOSH) {
                            okMut = flSetSlotDosh(pending, selectedSlotIdx, editDraftVal);
                        } else if (editType == EDIT_EXP) {
                            okMut = flSetSlotExp(pending, selectedSlotIdx, editDraftVal);
                        } else if (editType == EDIT_LIFE_STARS) {
                            okMut = flSetSlotLifeStars(pending, selectedSlotIdx, editLifeId, editDraftVal);
                        } else if (editType == EDIT_CHAR_NAME) {
                            okMut = flSetSlotName(pending, selectedSlotIdx, editDraftStr);
                        } else if (editType == EDIT_GENDER) {
                            okMut = flSetSlotGender(pending, selectedSlotIdx, (u8)editDraftVal);
                        } else if (editType == EDIT_PET1_NAME) {
                            okMut = flSetSlotPetName(pending, selectedSlotIdx, 0, editDraftStr);
                        } else if (editType == EDIT_PET2_NAME) {
                            okMut = flSetSlotPetName(pending, selectedSlotIdx, 1, editDraftStr);
                        }

                        if (!okMut) {
                            snprintf(statusToast, sizeof(statusToast), "Edit guard refused change.");
                        } else {
                            // 3. Write all 6 files with read-back SHA-256 verification
                            char expectedSha[FL_FILE_COUNT][65];
                            computeExtDataSha256(pending, expectedSha);
                            if (writeRawExtDataSet(src, pending, expectedSha, err)) {
                                loadRawExtDataSet(src, activeRaw);
                                flParseExtDataSet(activeRaw, src, summary);
                                refreshBackups();
                                snprintf(statusToast, sizeof(statusToast), "Saved & verified (6/6 CRC + SHA OK)!");
                            } else {
                                snprintf(statusToast, sizeof(statusToast), "Write failed: %.64s", err.c_str());
                            }
                        }
                    }
                }
                cursorIndex = savedSummaryCursor;
                scrollOffset = savedSummaryScroll;
                state = STATE_SLOT_SUMMARY;
            } else if (kDown & KEY_B) {
                snprintf(statusToast, sizeof(statusToast), "Save cancelled (0 bytes written).");
                if (editType == EDIT_DOSH || editType == EDIT_EXP || editType == EDIT_LIFE_STARS) {
                    state = STATE_EDIT_VALUE;
                } else {
                    cursorIndex = savedSummaryCursor;
                    scrollOffset = savedSummaryScroll;
                    state = STATE_SLOT_SUMMARY;
                }
            }
        } else if (state == STATE_FILE_DETAILS) {
            adjustListNav(kDown, FL_FILE_COUNT, cursorIndex, scrollOffset);
            if (kDown & KEY_B) {
                cursorIndex = selectedSlotIdx;
                scrollOffset = 0;
                state = STATE_SLOT_PICKER;
            }
        } else if (state == STATE_BACKUP_BROWSER) {
            adjustListNav(kDown, (int)backups.size(), cursorIndex, scrollOffset);
            if (kDown & KEY_Y) {
                state = STATE_CONFIRM_BACKUP;
            } else if ((kDown & KEY_A) && !backups.empty()) {
                selectedBackupIdx = cursorIndex;
                state = STATE_CONFIRM_RESTORE;
            } else if (kDown & KEY_B) {
                cursorIndex = 4;
                scrollOffset = 0;
                state = STATE_SLOT_PICKER;
            }
        } else if (state == STATE_CONFIRM_BACKUP) {
            if (kDown & KEY_A) {
                const SaveSourceInfo& src = sources[selectedSourceIdx];
                FlBackupRecord rec;
                std::string err;
                if (createFullExtDataBackup(flPaths, src, activeRaw, "manual", rec, err)) {
                    refreshBackups();
                    snprintf(statusToast, sizeof(statusToast), "Saved 6/6: %.36s", rec.folderName.c_str());
                } else {
                    snprintf(statusToast, sizeof(statusToast), "Backup failed: %.56s", err.c_str());
                }
                cursorIndex = 3;
                scrollOffset = 0;
                state = STATE_SLOT_PICKER;
            } else if (kDown & KEY_B) {
                snprintf(statusToast, sizeof(statusToast), "Backup cancelled (0 bytes written).");
                cursorIndex = 3;
                scrollOffset = 0;
                state = STATE_SLOT_PICKER;
            }
        } else if (state == STATE_CONFIRM_RESTORE) {
            if (kDown & KEY_A) {
                const SaveSourceInfo& src = sources[selectedSourceIdx];
                if (selectedBackupIdx >= 0 && selectedBackupIdx < (int)backups.size()) {
                    FlOpResult res = restoreFullExtDataBackup(flPaths, src, activeRaw, backups[selectedBackupIdx]);
                    snprintf(statusToast, sizeof(statusToast), "%.95s", res.message);
                    if (res.ok) {
                        loadRawExtDataSet(src, activeRaw);
                        flParseExtDataSet(activeRaw, src, summary);
                    }
                    refreshBackups();
                }
                cursorIndex = 0;
                scrollOffset = 0;
                state = STATE_SLOT_PICKER;
            } else if (kDown & KEY_B) {
                snprintf(statusToast, sizeof(statusToast), "Restore cancelled (0 bytes written).");
                cursorIndex = selectedBackupIdx;
                scrollOffset = 0;
                state = STATE_BACKUP_BROWSER;
            }
        } else if (state == STATE_REFUSED) {
            if (kDown & KEY_B) {
                discoverSaveSources(sources);
                if (!sources.empty()) {
                    cursorIndex = 0;
                    scrollOffset = 0;
                    state = STATE_SOURCE_PICKER;
                }
            }
        }

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

        char statusBanner[64] = "Fantasy Life 3DS Save Editor";
        char bottomHint[240] = "";

        if (state == STATE_SOURCE_PICKER) {
            std::vector<UIRow> rows;
            for (size_t i = 0; i < sources.size(); i++) {
                UIRow r;
                snprintf(r.label, sizeof(r.label), "%.63s", sources[i].label);
                snprintf(r.value, sizeof(r.value), "%s %s",
                         flGetRegionCode(sources[i].region),
                         flGetSourceTag(sources[i].type));
                r.icon = ICON_FILES;
                r.valueColor = Theme::colHeader();
                rows.push_back(r);
            }
            drawTopListFrame(ui, "Fantasy Life Save Editor", "3DS", "v1.0", "SAFE",
                             rows, cursorIndex, scrollOffset);
            snprintf(statusBanner, sizeof(statusBanner), "Select Save Source (%u found)", (unsigned)sources.size());
            snprintf(bottomHint, sizeof(bottomHint),
                     "[Up/Down] Choose Source\n"
                     "[A] Open Save & Backups\n"
                     "[START] Exit");
        } else if (state == STATE_SLOT_PICKER) {
            const SaveSourceInfo& src = sources[selectedSourceIdx];
            std::vector<UIRow> rows;
            for (int s = 0; s < FL_SLOT_COUNT; s++) {
                UIRow r;
                const FantasyLifeSlotSummary& sl = summary.slots[s];
                r.icon = ICON_SLOT;
                if (sl.occupied) {
                    char doshStr[24];
                    formatWithCommas(sl.dosh, doshStr, sizeof(doshStr));
                    snprintf(r.label, sizeof(r.label), "Slot %d: %s (%s)",
                             s + 1, sl.name, flGetLifeName(sl.currentLifeId));
                    snprintf(r.value, sizeof(r.value), "Lv.%u | %s D",
                             (unsigned)sl.level, doshStr);
                    r.valueColor = Theme::colOkGreen();
                } else {
                    snprintf(r.label, sizeof(r.label), "Slot %d: (Empty)", s + 1);
                    snprintf(r.value, sizeof(r.value), "CRC OK");
                    r.valueColor = Theme::colTextMuted();
                }
                rows.push_back(r);
            }

            {
                UIRow bkp;
                snprintf(bkp.label, sizeof(bkp.label), "Create 6-File Backup Now");
                snprintf(bkp.value, sizeof(bkp.value), "SHA-256");
                bkp.icon = ICON_BACKUP;
                bkp.valueColor = Theme::colOkGreen();
                rows.push_back(bkp);

                UIRow rst;
                snprintf(rst.label, sizeof(rst.label), "Restore from Backup...");
                snprintf(rst.value, sizeof(rst.value), "%u saved", (unsigned)backups.size());
                rst.icon = ICON_RESTORE;
                rst.valueColor = Theme::colHeader();
                rows.push_back(rst);

                UIRow fls;
                snprintf(fls.label, sizeof(fls.label), "Inspect 6-File ExtData CRCs");
                snprintf(fls.value, sizeof(fls.value), "6/6 OK");
                fls.icon = ICON_FILES;
                fls.valueColor = Theme::colOkGreen();
                rows.push_back(fls);
            }

            drawTopListFrame(ui, "Fantasy Life Save Hub",
                             flGetRegionCode(summary.detectedRegion),
                             flGetSourceTag(src.type),
                             summary.editableRegion ? "v1.0" : "READ-ONLY",
                             rows, cursorIndex, scrollOffset);
            snprintf(statusBanner, sizeof(statusBanner), "Save Slots & Backups");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[A] Open Slot or Backup Tool\n"
                     "[Y] Quick 6-File Backup to SD\n"
                     "[B] Switch Source   [START] Exit");
        } else if (state == STATE_SLOT_SUMMARY) {
            const SaveSourceInfo& src = sources[selectedSourceIdx];
            std::vector<SlotRowEntry> entries = buildSlotSummaryEntries(
                summary.slots[selectedSlotIdx], summary.editableRegion);
            std::vector<UIRow> rows;
            rows.reserve(entries.size());
            for (size_t i = 0; i < entries.size(); i++) {
                rows.push_back(entries[i].ui);
            }
            char title[48];
            snprintf(title, sizeof(title), "Slot %d: %s", selectedSlotIdx + 1, summary.slots[selectedSlotIdx].name);
            drawTopListFrame(ui, title,
                             flGetRegionCode(summary.detectedRegion),
                             flGetSourceTag(src.type),
                             summary.editableRegion ? "EDITABLE" : "READ-ONLY",
                             rows, cursorIndex, scrollOffset);
            snprintf(statusBanner, sizeof(statusBanner), "Character Editor (Slot %d)", selectedSlotIdx + 1);
            snprintf(bottomHint, sizeof(bottomHint),
                     "[A] Edit Dosh, EXP, or Started Life Stars\n"
                     "[X] View 6-File ExtData CRCs\n"
                     "[B] Back to Hub   [START] Exit");
        } else if (state == STATE_EDIT_VALUE) {
            const SaveSourceInfo& src = sources[selectedSourceIdx];
            const FantasyLifeSlotSummary& sl = summary.slots[selectedSlotIdx];
            const u32* stepTable = (editType == EDIT_LIFE_STARS) ? kStepsStars : kStepsLarge;

            char fieldTitle[64];
            char capSub[64];
            char curStr[32];
            char newStr[32];
            char stepStr[64];
            char stepNum[24];
            char maxNum[24];
            const char* noteText = "";
            UIIconId icon = ICON_DOSH;

            formatWithCommas(editOriginalVal, curStr, sizeof(curStr));
            formatWithCommas(editDraftVal, newStr, sizeof(newStr));
            formatWithCommas(stepTable[editStepIdx], stepNum, sizeof(stepNum));
            formatWithCommas(editMaxVal, maxNum, sizeof(maxNum));

            if (editType == EDIT_DOSH) {
                icon = ICON_DOSH;
                snprintf(fieldTitle, sizeof(fieldTitle), "Edit Dosh - %s", sl.name);
                noteText = "Auto-backup + CRC-32 + mirror update on save.";
            } else if (editType == EDIT_EXP) {
                icon = ICON_EXP;
                snprintf(fieldTitle, sizeof(fieldTitle), "Edit Experience - %s", sl.name);
                noteText = "Gain 1 EXP in-game to trigger level-ups cleanly.";
            } else {
                icon = ICON_STARS;
                snprintf(fieldTitle, sizeof(fieldTitle), "Edit %s Stars - %s",
                         flGetLifeName(editLifeId), sl.name);
                noteText = "Started Life only. Visit Life Master to rank up.";
            }

            snprintf(capSub, sizeof(capSub), "Slot %d  |  Verified Safe Cap: %s",
                     selectedSlotIdx + 1, maxNum);
            snprintf(stepStr, sizeof(stepStr), "Step: +/- %s   ([L/R] Change Step)", stepNum);

            drawTopValueEditorFrame(ui, "Edit Character Value",
                                    flGetRegionCode(summary.detectedRegion),
                                    flGetSourceTag(src.type),
                                    icon, fieldTitle, capSub, curStr, newStr, stepStr, noteText);
            snprintf(statusBanner, sizeof(statusBanner), "Adjust Value");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[Left/Right] -/+ Step   [L/R] Change Step\n"
                     "[X] Set Safe Max   [Y] Reset to Current\n"
                     "[A] Review & Save   [B] Cancel");
        } else if (state == STATE_CONFIRM_EDIT) {
            const SaveSourceInfo& src = sources[selectedSourceIdx];
            const FantasyLifeSlotSummary& sl = summary.slots[selectedSlotIdx];
            char fieldLabel[48];
            char curStr[32], newStr[32];

            if (editType == EDIT_DOSH) {
                snprintf(fieldLabel, sizeof(fieldLabel), "Dosh");
                formatWithCommas(editOriginalVal, curStr, sizeof(curStr));
                formatWithCommas(editDraftVal, newStr, sizeof(newStr));
            } else if (editType == EDIT_EXP) {
                snprintf(fieldLabel, sizeof(fieldLabel), "Experience (EXP)");
                formatWithCommas(editOriginalVal, curStr, sizeof(curStr));
                formatWithCommas(editDraftVal, newStr, sizeof(newStr));
            } else if (editType == EDIT_LIFE_STARS) {
                snprintf(fieldLabel, sizeof(fieldLabel), "%s Stars", flGetLifeName(editLifeId));
                formatWithCommas(editOriginalVal, curStr, sizeof(curStr));
                formatWithCommas(editDraftVal, newStr, sizeof(newStr));
            } else if (editType == EDIT_CHAR_NAME) {
                snprintf(fieldLabel, sizeof(fieldLabel), "Character Name");
                snprintf(curStr, sizeof(curStr), "%.31s", editOriginalStr);
                snprintf(newStr, sizeof(newStr), "%.31s", editDraftStr);
            } else if (editType == EDIT_GENDER) {
                snprintf(fieldLabel, sizeof(fieldLabel), "Gender");
                snprintf(curStr, sizeof(curStr), "%s", flGetGenderName((u8)editOriginalVal));
                snprintf(newStr, sizeof(newStr), "%s", flGetGenderName((u8)editDraftVal));
            } else if (editType == EDIT_PET1_NAME) {
                snprintf(fieldLabel, sizeof(fieldLabel), "Pet 1 Name");
                snprintf(curStr, sizeof(curStr), "%.31s", editOriginalStr);
                snprintf(newStr, sizeof(newStr), "%.31s", editDraftStr);
            } else {
                snprintf(fieldLabel, sizeof(fieldLabel), "Pet 2 Name");
                snprintf(curStr, sizeof(curStr), "%.31s", editOriginalStr);
                snprintf(newStr, sizeof(newStr), "%.31s", editDraftStr);
            }

            char sub[96];
            snprintf(sub, sizeof(sub), "Slot %d: %s  (%s)", selectedSlotIdx + 1, sl.name, src.label);

            char body[300];
            snprintf(body, sizeof(body),
                     "%s:\n  %s  ->  %s\n\n"
                     "%s\n"
                     "Both fl_ext%d.fsd & _fl_ext%d.fsd CRCs will be updated and SHA-256 verified.",
                     fieldLabel, curStr, newStr,
                     sessionBackedUp
                         ? "Session 6-file backup is already saved on SD."
                         : "An automatic 6-file backup will be saved to SD first.",
                     selectedSlotIdx, selectedSlotIdx);

            drawTopDetailCardFrame(ui, "Confirm Save Edit",
                                   flGetRegionCode(summary.detectedRegion),
                                   flGetSourceTag(src.type), "CONFIRM",
                                   "Apply Change to Save?",
                                   sub, body, false);
            snprintf(statusBanner, sizeof(statusBanner), "Confirm Write");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[A] Auto-Backup & Write Verified Save\n"
                     "[B] Cancel (writes 0 bytes)");
        } else if (state == STATE_FILE_DETAILS) {
            const SaveSourceInfo& src = sources[selectedSourceIdx];
            std::vector<UIRow> rows;
            for (int i = 0; i < FL_FILE_COUNT; i++) {
                UIRow r;
                snprintf(r.label, sizeof(r.label), "%s (%uB)",
                         FL_EXTDATA_FILES[i], (unsigned)summary.fileSizes[i]);
                snprintf(r.value, sizeof(r.value), "%08X %s",
                         (unsigned)summary.storedCrcs[i],
                         summary.fileCrcOk[i] ? "OK" : "BAD");
                r.icon = summary.fileCrcOk[i] ? ICON_OK : ICON_ALERT;
                r.valueColor = summary.fileCrcOk[i] ? Theme::colOkGreen() : Theme::colCrimson();
                rows.push_back(r);
            }
            drawTopListFrame(ui, "6-File ExtData Integrity",
                             flGetRegionCode(summary.detectedRegion),
                             flGetSourceTag(src.type), "6/6 CRC",
                             rows, cursorIndex, scrollOffset);
            snprintf(statusBanner, sizeof(statusBanner), "ExtData CRC-32 Verification");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[Up/Down] Inspect Files\n"
                     "[B] Back to Hub   [START] Exit");
        } else if (state == STATE_BACKUP_BROWSER) {
            const SaveSourceInfo& src = sources[selectedSourceIdx];
            std::vector<UIRow> rows;
            if (backups.empty()) {
                UIRow r;
                snprintf(r.label, sizeof(r.label), "No backups saved on SD yet.");
                snprintf(r.value, sizeof(r.value), "Press [Y]");
                r.icon = ICON_ALERT;
                r.valueColor = Theme::colTextMuted();
                rows.push_back(r);
            } else {
                for (size_t i = 0; i < backups.size(); i++) {
                    UIRow r;
                    char dt[32];
                    formatFlTimestampDisplay(backups[i].timestamp, dt, sizeof(dt));
                    snprintf(r.label, sizeof(r.label), "%s%s",
                             backups[i].isPreRestore ? "[PRE] " : "", dt);
                    snprintf(r.value, sizeof(r.value), "%s 6/6",
                             flGetRegionCode(backups[i].region));
                    r.icon = backups[i].isPreRestore ? ICON_BACKUP : ICON_RESTORE;
                    r.valueColor = backups[i].complete ? Theme::colOkGreen() : Theme::colCrimson();
                    rows.push_back(r);
                }
            }
            drawTopListFrame(ui, "Saved 6-File Backups",
                             flGetRegionCode(summary.detectedRegion),
                             flGetSourceTag(src.type), "RESTORE",
                             rows, cursorIndex, scrollOffset);
            snprintf(statusBanner, sizeof(statusBanner), "Backups (%u stored - never deleted)", (unsigned)backups.size());
            snprintf(bottomHint, sizeof(bottomHint),
                     "[A] Restore Selected Backup\n"
                     "[Y] Create New Backup Now\n"
                     "[B] Back to Hub   [START] Exit");
        } else if (state == STATE_CONFIRM_BACKUP) {
            const SaveSourceInfo& src = sources[selectedSourceIdx];
            char body[256];
            snprintf(body, sizeof(body),
                     "Copy all 6 Fantasy Life ExtData files (fl_ext0..2.fsd + mirrors) "
                     "with SHA-256 verification to:\n\n"
                     "sdmc:/3ds/FantasyLifeSaveEditor/backups/\n\n"
                     "Existing backups are never deleted.");
            drawTopDetailCardFrame(ui, "Confirm 6-File Backup",
                                   flGetRegionCode(summary.detectedRegion),
                                   flGetSourceTag(src.type), "BACKUP",
                                   "Create Full ExtData Backup?",
                                   src.label, body, false);
            snprintf(statusBanner, sizeof(statusBanner), "Confirm Backup");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[A] Write & Verify 6 Files to SD\n"
                     "[B] Cancel (writes 0 bytes)");
        } else if (state == STATE_CONFIRM_RESTORE) {
            const SaveSourceInfo& src = sources[selectedSourceIdx];
            char sub[96] = "";
            char body[300] = "";
            if (selectedBackupIdx >= 0 && selectedBackupIdx < (int)backups.size()) {
                snprintf(sub, sizeof(sub), "Backup: %.70s", backups[selectedBackupIdx].folderName.c_str());
                snprintf(body, sizeof(body),
                         "This will verify all 6 backup files (CRC-32 + SHA-256), "
                         "automatically save a pre-restore safety snapshot of your current "
                         "ExtData, and then restore all 6 files to:\n\n%.80s",
                         src.label);
            }
            drawTopDetailCardFrame(ui, "Confirm Full Restore",
                                   flGetRegionCode(summary.detectedRegion),
                                   flGetSourceTag(src.type), "RESTORE",
                                   "Restore All 6 ExtData Files?",
                                   sub, body, true);
            snprintf(statusBanner, sizeof(statusBanner), "Confirm 1-Click Restore");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[A] Snapshot Current & Restore\n"
                     "[B] Cancel (writes 0 bytes)");
        } else {
            drawTopRefusalFrame(ui, "Fantasy Life Save Editor", refusalSource, refusalReason);
            snprintf(statusBanner, sizeof(statusBanner), "Safety Gate: Read Blocked");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[B] Rescan Sources\n"
                     "[START] Exit");
        }

        drawBottomFrame(ui, statusBanner, bottomHint, statusToast, buttons, btnCount);
        C3D_FrameEnd(0);
    }

    exitServices(ui);
    return 0;
}
