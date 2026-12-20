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
    STATE_REFUSED
};

static void formatPlayTime(u32 sec, char* out, size_t outSize) {
    u32 hrs = sec / 3600u;
    u32 mins = (sec % 3600u) / 60u;
    snprintf(out, outSize, "%03u:%02u", (unsigned)hrs, (unsigned)mins);
}

static std::vector<UIRow> buildSlotSummaryRows(const FantasyLifeSlotSummary& slot) {
    std::vector<UIRow> rows;
    auto push = [&](const char* lbl, const char* val, u32 col = 0) {
        UIRow r;
        snprintf(r.label, sizeof(r.label), "%.63s", lbl);
        snprintf(r.value, sizeof(r.value), "%.47s", val);
        r.valueColor = col;
        rows.push_back(r);
    };

    char buf[48];
    push("Character Name", slot.name[0] ? slot.name : "(Empty)");
    push("Current Life", flGetLifeName(slot.currentLifeId), Theme::colHeader());

    snprintf(buf, sizeof(buf), "Lv.%u  (Pts: %u)", (unsigned)slot.level, (unsigned)slot.pointsRemaining);
    push("Level & Points", buf);

    snprintf(buf, sizeof(buf), "%u", (unsigned)slot.exp);
    push("Experience (EXP)", buf);

    snprintf(buf, sizeof(buf), "%u Dosh", (unsigned)slot.dosh);
    push("Dosh", buf, Theme::colOkGreen());

    snprintf(buf, sizeof(buf), "%u", (unsigned)slot.bliss);
    push("Bliss (Read-Only)", buf);

    formatPlayTime(slot.playTimeSeconds, buf, sizeof(buf));
    push("Play Time", buf);

    snprintf(buf, sizeof(buf), "%.0f / %.0f  (Bag %u)", slot.maxHp, slot.maxSp, (unsigned)slot.bagCapacity);
    push("HP / SP & Bag", buf);

    push("Gender", flGetGenderName(slot.gender));

    if (slot.pet1Name[0] || slot.pet2Name[0]) {
        snprintf(buf, sizeof(buf), "%.20s%s%.20s",
                 slot.pet1Name[0] ? slot.pet1Name : "",
                 (slot.pet1Name[0] && slot.pet2Name[0]) ? ", " : "",
                 slot.pet2Name[0] ? slot.pet2Name : "");
        push("Pets", buf);
    }

    for (int i = 0; i < slot.startedLifeCount; i++) {
        const LifeProgress& lp = slot.startedLives[i];
        char lbl[48];
        snprintf(lbl, sizeof(lbl), "Life: %s", flGetLifeName(lp.lifeId));
        snprintf(buf, sizeof(buf), "%u Stars (%s)", (unsigned)lp.stars, flGetRankName(lp.rank));
        push(lbl, buf, Theme::colHeader());
    }

    push("CRC-32 & Mirror",
         (slot.crcOk && slot.mirrorMatches) ? "Verified OK" : "Check Details",
         (slot.crcOk && slot.mirrorMatches) ? Theme::colOkGreen() : Theme::colCrimson());
    return rows;
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    UIShellContext ui;
    initServices(ui);

    std::vector<SaveSourceInfo> sources;
    discoverSaveSources(sources);

    MenuState state = sources.empty() ? STATE_REFUSED : STATE_SOURCE_PICKER;
    int selectedSourceIdx = 0;
    int selectedSlotIdx = 0;
    int cursorIndex = 0;
    int scrollOffset = 0;

    RawExtDataSet activeRaw;
    FantasyLifeSaveSummary summary;
    char refusalSource[96] = "No Fantasy Life ExtData Found";
    char refusalReason[192] =
        "Could not find Fantasy Life (3DS) ExtData (0x00001132) or a Checkpoint "
        "export under sdmc:/3ds/Checkpoint/extdata/. Launch Fantasy Life once to "
        "create ExtData, or export it with Checkpoint.";

    char statusToast[96] = "M1 Read-Only Preview (No writes enabled)";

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
        cursorIndex = 0;
        scrollOffset = 0;
        state = STATE_SLOT_PICKER;
        snprintf(statusToast, sizeof(statusToast),
                 "Loaded %d/3 occupied slot(s) - CRC OK", summary.occupiedSlotCount);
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
            buttons[0] = {10.0f,  186.0f, 94.0f, 40.0f, KEY_A, "Inspect",
                          Theme::colHeader(), Theme::colGold(), Theme::colTextLight()};
            buttons[1] = {112.0f, 186.0f, 94.0f, 40.0f, KEY_X, "6 Files",
                          Theme::colCard(), Theme::colCardBorder(), Theme::colTextDark()};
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
            adjustListNav(kDown, FL_SLOT_COUNT, cursorIndex, scrollOffset);
            if (kDown & KEY_A) {
                if (summary.slots[cursorIndex].occupied) {
                    selectedSlotIdx = cursorIndex;
                    cursorIndex = 0;
                    scrollOffset = 0;
                    state = STATE_SLOT_SUMMARY;
                } else {
                    snprintf(statusToast, sizeof(statusToast), "Slot %d is empty.", cursorIndex + 1);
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
        char bottomHint[192] = "";

        if (state == STATE_SOURCE_PICKER) {
            std::vector<UIRow> rows;
            for (size_t i = 0; i < sources.size(); i++) {
                UIRow r;
                snprintf(r.label, sizeof(r.label), "%.63s", sources[i].label);
                snprintf(r.value, sizeof(r.value), "%s %s",
                         flGetRegionCode(sources[i].region),
                         flGetSourceTag(sources[i].type));
                r.valueColor = Theme::colHeader();
                rows.push_back(r);
            }
            drawTopListFrame(ui, "Fantasy Life Save Editor", "3DS", "M1", true,
                             rows, cursorIndex, scrollOffset);
            snprintf(statusBanner, sizeof(statusBanner), "Select Save Source (%u found)", (unsigned)sources.size());
            snprintf(bottomHint, sizeof(bottomHint),
                     "[Up/Down] Choose Source\n"
                     "[A] Open Read-Only Summary\n"
                     "[START] Exit");
        } else if (state == STATE_SLOT_PICKER) {
            const SaveSourceInfo& src = sources[selectedSourceIdx];
            std::vector<UIRow> rows;
            for (int s = 0; s < FL_SLOT_COUNT; s++) {
                UIRow r;
                const FantasyLifeSlotSummary& sl = summary.slots[s];
                if (sl.occupied) {
                    snprintf(r.label, sizeof(r.label), "Slot %d: %s (%s)",
                             s + 1, sl.name, flGetLifeName(sl.currentLifeId));
                    snprintf(r.value, sizeof(r.value), "Lv.%u | %u Dosh",
                             (unsigned)sl.level, (unsigned)sl.dosh);
                    r.valueColor = Theme::colOkGreen();
                } else {
                    snprintf(r.label, sizeof(r.label), "Slot %d: (Empty)", s + 1);
                    snprintf(r.value, sizeof(r.value), "CRC OK");
                    r.valueColor = Theme::colTextMuted();
                }
                rows.push_back(r);
            }
            drawTopListFrame(ui, "Select Save Slot",
                             flGetRegionCode(summary.detectedRegion),
                             flGetSourceTag(src.type), true,
                             rows, cursorIndex, scrollOffset);
            snprintf(statusBanner, sizeof(statusBanner), "Save Slots (Read-Only)");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[A] Inspect Slot Details\n"
                     "[X] View 6-File ExtData CRCs\n"
                     "[B] Switch Source   [START] Exit");
        } else if (state == STATE_SLOT_SUMMARY) {
            const SaveSourceInfo& src = sources[selectedSourceIdx];
            std::vector<UIRow> rows = buildSlotSummaryRows(summary.slots[selectedSlotIdx]);
            char title[48];
            snprintf(title, sizeof(title), "Slot %d: %s", selectedSlotIdx + 1, summary.slots[selectedSlotIdx].name);
            drawTopListFrame(ui, title,
                             flGetRegionCode(summary.detectedRegion),
                             flGetSourceTag(src.type), true,
                             rows, cursorIndex, scrollOffset);
            snprintf(statusBanner, sizeof(statusBanner), "Read-Only Slot Summary");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[Up/Down] Scroll Stats & Lives\n"
                     "[X] View 6-File ExtData CRCs\n"
                     "[B] Back to Slots   [START] Exit");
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
                r.valueColor = summary.fileCrcOk[i] ? Theme::colOkGreen() : Theme::colCrimson();
                rows.push_back(r);
            }
            drawTopListFrame(ui, "6-File ExtData Integrity",
                             flGetRegionCode(summary.detectedRegion),
                             flGetSourceTag(src.type), true,
                             rows, cursorIndex, scrollOffset);
            snprintf(statusBanner, sizeof(statusBanner), "ExtData CRC-32 Check");
            snprintf(bottomHint, sizeof(bottomHint),
                     "[Up/Down] Inspect Files\n"
                     "[B] Back   [START] Exit");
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
