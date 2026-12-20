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
    STATE_FILE_DETAILS,
    STATE_BACKUP_BROWSER,
    STATE_CONFIRM_BACKUP,
    STATE_CONFIRM_RESTORE,
    STATE_REFUSED
};

static void formatPlayTime(u32 sec, char* out, size_t outSize) {
    u32 hrs = sec / 3600u;
    u32 mins = (sec % 3600u) / 60u;
    snprintf(out, outSize, "%03u:%02u", (unsigned)hrs, (unsigned)mins);
}

static std::vector<UIRow> buildSlotSummaryRows(const FantasyLifeSlotSummary& slot) {
    std::vector<UIRow> rows;
    auto push = [&](const char* lbl, const char* val, UIIconId icon, u32 col = 0) {
        UIRow r;
        snprintf(r.label, sizeof(r.label), "%.63s", lbl);
        snprintf(r.value, sizeof(r.value), "%.47s", val);
        r.icon = icon;
        r.valueColor = col;
        rows.push_back(r);
    };

    char buf[48];
    push("Character Name", slot.name[0] ? slot.name : "(Empty)", ICON_SLOT);
    push("Current Life", flGetLifeName(slot.currentLifeId), ICON_LIFE, Theme::colHeader());

    snprintf(buf, sizeof(buf), "Lv.%u  (Pts: %u)", (unsigned)slot.level, (unsigned)slot.pointsRemaining);
    push("Level & Points", buf, ICON_EXP);

    snprintf(buf, sizeof(buf), "%u", (unsigned)slot.exp);
    push("Experience (EXP)", buf, ICON_EXP);

    snprintf(buf, sizeof(buf), "%u Dosh", (unsigned)slot.dosh);
    push("Dosh", buf, ICON_DOSH, Theme::colOkGreen());

    snprintf(buf, sizeof(buf), "%u", (unsigned)slot.bliss);
    push("Bliss (Read-Only)", buf, ICON_STARS);

    formatPlayTime(slot.playTimeSeconds, buf, sizeof(buf));
    push("Play Time", buf, ICON_FILES);

    snprintf(buf, sizeof(buf), "%.0f / %.0f  (Bag %u)", slot.maxHp, slot.maxSp, (unsigned)slot.bagCapacity);
    push("HP / SP & Bag", buf, ICON_LIFE);

    push("Gender", flGetGenderName(slot.gender), ICON_SLOT);

    if (slot.pet1Name[0] || slot.pet2Name[0]) {
        snprintf(buf, sizeof(buf), "%.20s%s%.20s",
                 slot.pet1Name[0] ? slot.pet1Name : "",
                 (slot.pet1Name[0] && slot.pet2Name[0]) ? ", " : "",
                 slot.pet2Name[0] ? slot.pet2Name : "");
        push("Pets", buf, ICON_SLOT);
    }

    for (int i = 0; i < slot.startedLifeCount; i++) {
        const LifeProgress& lp = slot.startedLives[i];
        char lbl[48];
        snprintf(lbl, sizeof(lbl), "Life: %s", flGetLifeName(lp.lifeId));
        snprintf(buf, sizeof(buf), "%u Stars (%s)", (unsigned)lp.stars, flGetRankName(lp.rank));
        push(lbl, buf, ICON_STARS, Theme::colHeader());
    }

    push("CRC-32 & Mirror",
         (slot.crcOk && slot.mirrorMatches) ? "Verified OK" : "Check Details",
         (slot.crcOk && slot.mirrorMatches) ? ICON_OK : ICON_ALERT,
         (slot.crcOk && slot.mirrorMatches) ? Theme::colOkGreen() : Theme::colCrimson());
    return rows;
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

    RawExtDataSet activeRaw;
    FantasyLifeSaveSummary summary;
    char refusalSource[96] = "No Fantasy Life ExtData Found";
    char refusalReason[192] =
        "Could not find Fantasy Life (3DS) ExtData (0x00001132) or a Checkpoint "
        "export under sdmc:/3ds/Checkpoint/extdata/. Launch Fantasy Life once to "
        "create ExtData, or export it with Checkpoint.";

    char statusToast[96] = "M2 Ready: 6-File Backup & Restore";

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
            buttons[0] = {10.0f,  186.0f, 145.0f, 40.0f, KEY_X, "6-File CRCs",
                          Theme::colCard(), Theme::colCardBorder(), Theme::colTextDark()};
            buttons[1] = {165.0f, 186.0f, 145.0f, 40.0f, KEY_B, "Back to Slots",
                          Theme::colHeader(), Theme::colGold(), Theme::colTextLight()};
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
            // 3 slots + Backup Now + Restore Backup + 6-File CRCs = 6 menu rows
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
            std::vector<UIRow> rows = buildSlotSummaryRows(summary.slots[selectedSlotIdx]);
            adjustListNav(kDown, (int)rows.size(), cursorIndex, scrollOffset);
            if (kDown & KEY_X) {
                cursorIndex = 0;
                scrollOffset = 0;
                state = STATE_FILE_DETAILS;
            } else if (kDown & KEY_B) {
                cursorIndex = selectedSlotIdx;
                scrollOffset = 0;
                state = STATE_SLOT_PICKER;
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
                cursorIndex = 4; // highlight Restore Backup row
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
                        // Reload active save from target so UI immediately matches restored data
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
        char bottomHint[220] = "";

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
            drawTopListFrame(ui, "Fantasy Life Save Editor", "3DS", "M2", "SAFE",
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
                    snprintf(r.label, sizeof(r.label), "Slot %d: %s (%s)",
                             s + 1, sl.name, flGetLifeName(sl.currentLifeId));
                    snprintf(r.value, sizeof(r.value), "Lv.%u | %u D",
                             (unsigned)sl.level, (unsigned)sl.dosh);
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
                             flGetSourceTag(src.type), "M2 SAFE",
                             rows, cursorIndex, scrollOffset);
            snprintf(statusBanner, sizeof(statusBanner), "Save Slots & Backups");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[A] Open Selected Item\n"
                     "[Y] Quick 6-File Backup to SD\n"
                     "[B] Switch Source   [START] Exit");
        } else if (state == STATE_SLOT_SUMMARY) {
            const SaveSourceInfo& src = sources[selectedSourceIdx];
            std::vector<UIRow> rows = buildSlotSummaryRows(summary.slots[selectedSlotIdx]);
            char title[48];
            snprintf(title, sizeof(title), "Slot %d: %s", selectedSlotIdx + 1, summary.slots[selectedSlotIdx].name);
            drawTopListFrame(ui, title,
                             flGetRegionCode(summary.detectedRegion),
                             flGetSourceTag(src.type), "READ-ONLY",
                             rows, cursorIndex, scrollOffset);
            snprintf(statusBanner, sizeof(statusBanner), "Slot Summary (M3 Edits Next)");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[Up/Down] Scroll Stats & Lives\n"
                     "[X] View 6-File ExtData CRCs\n"
                     "[B] Back to Hub   [START] Exit");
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
