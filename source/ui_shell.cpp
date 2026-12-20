#include "ui_shell.h"

#ifndef HOST_TEST
#include "sprites.h"
#endif

#include <stdio.h>
#include <string.h>

u32 hitTestTouchButtons(const touchPosition& touch, const TouchButton* buttons, int buttonCount) {
    if (!buttons || buttonCount <= 0) return 0;
    for (int i = 0; i < buttonCount; i++) {
        const TouchButton& b = buttons[i];
        if ((float)touch.px >= b.x && (float)touch.px <= (b.x + b.w) &&
            (float)touch.py >= b.y && (float)touch.py <= (b.y + b.h)) {
            return b.keyMask;
        }
    }
    return 0;
}

void adjustListNav(u32 kDown, int totalItems, int& cursorIndex, int& scrollOffset) {
    if (totalItems <= 0) {
        cursorIndex = 0;
        scrollOffset = 0;
        return;
    }
    if (kDown & KEY_DUP) {
        cursorIndex = (cursorIndex > 0) ? (cursorIndex - 1) : (totalItems - 1);
    } else if (kDown & KEY_DDOWN) {
        cursorIndex = (cursorIndex + 1 < totalItems) ? (cursorIndex + 1) : 0;
    }
    if (cursorIndex < 0) cursorIndex = 0;
    if (cursorIndex >= totalItems) cursorIndex = totalItems - 1;

    if (cursorIndex < scrollOffset) {
        scrollOffset = cursorIndex;
    } else if (cursorIndex >= scrollOffset + MAX_VISIBLE_ROWS) {
        scrollOffset = cursorIndex - MAX_VISIBLE_ROWS + 1;
    }
    if (scrollOffset < 0) scrollOffset = 0;
}

#ifndef HOST_TEST

static int iconIdToSpriteIdx(UIIconId id) {
    switch (id) {
        case ICON_DOSH:    return sprites_icon_dosh_idx;
        case ICON_EXP:     return sprites_icon_exp_idx;
        case ICON_STARS:   return sprites_icon_stars_idx;
        case ICON_LIFE:    return sprites_icon_life_idx;
        case ICON_BACKUP:  return sprites_icon_backup_idx;
        case ICON_RESTORE: return sprites_icon_restore_idx;
        case ICON_FILES:   return sprites_icon_files_idx;
        case ICON_SLOT:    return sprites_icon_slot_idx;
        case ICON_OK:      return sprites_icon_ok_idx;
        case ICON_ALERT:   return sprites_icon_alert_idx;
        default:           return -1;
    }
}

static void drawSpriteAt(UIShellContext& ctx, int spriteIdx, float x, float y, float z) {
    if (!ctx.spriteSheet || spriteIdx < 0) return;
    C2D_Image img = C2D_SpriteSheetGetImage(ctx.spriteSheet, (size_t)spriteIdx);
    C2D_DrawImageAt(img, x, y, z, nullptr, 1.0f, 1.0f);
}

void initServices(UIShellContext& ctx) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();

    ctx.topTarget    = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    ctx.bottomTarget = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    ctx.topBuf       = C2D_TextBufNew(4096);
    ctx.bottomBuf    = C2D_TextBufNew(2048);
    ctx.spriteSheet  = nullptr;
    ctx.romfsMounted = R_SUCCEEDED(romfsInit());
    if (ctx.romfsMounted) {
        ctx.spriteSheet = C2D_SpriteSheetLoad("romfs:/gfx/sprites.t3x");
    }
}

void exitServices(UIShellContext& ctx) {
    if (ctx.spriteSheet) {
        C2D_SpriteSheetFree(ctx.spriteSheet);
        ctx.spriteSheet = nullptr;
    }
    if (ctx.romfsMounted) {
        romfsExit();
        ctx.romfsMounted = false;
    }
    if (ctx.bottomBuf) C2D_TextBufDelete(ctx.bottomBuf);
    if (ctx.topBuf)    C2D_TextBufDelete(ctx.topBuf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
}

void drawPanel(float x, float y, float w, float h, float z, u32 fillColor, u32 borderColor) {
    C2D_DrawRectSolid(x, y, z, w, h, borderColor);
    C2D_DrawRectSolid(x + 2.0f, y + 2.0f, z, w - 4.0f, h - 4.0f, fillColor);
}

void drawStorybookCard(float x, float y, float w, float h, float z, u32 fillColor, u32 borderColor) {
    // Soft drop shadow
    C2D_DrawRectSolid(x + 3.0f, y + 3.0f, z, w, h, Theme::colCardShadow());
    // Wood-brown outer frame
    C2D_DrawRectSolid(x, y, z, w, h, borderColor);
    // Warm gold inner trim
    C2D_DrawRectSolid(x + 2.0f, y + 2.0f, z, w - 4.0f, h - 4.0f, Theme::colGold());
    // Parchment interior
    C2D_DrawRectSolid(x + 3.5f, y + 3.5f, z, w - 7.0f, h - 7.0f, fillColor);
}

void drawTextShadowed(C2D_TextBuf buf, const char* str, float x, float y,
                      float scaleX, float scaleY, u32 color, u32 shadowColor) {
    if (!str || !str[0]) return;
    C2D_Text txt;
    C2D_TextParse(&txt, buf, str);
    C2D_TextOptimize(&txt);
    C2D_DrawText(&txt, C2D_WithColor, x + 1.0f, y + 1.0f, 0.5f, scaleX, scaleY, shadowColor);
    C2D_DrawText(&txt, C2D_WithColor, x, y, 0.5f, scaleX, scaleY, color);
}

void drawTextRight(C2D_TextBuf buf, const char* str, float rightX, float y,
                   float scaleX, float scaleY, u32 color, u32 shadowColor) {
    if (!str || !str[0]) return;
    C2D_Text txt;
    C2D_TextParse(&txt, buf, str);
    C2D_TextOptimize(&txt);
    float w = 0.0f, h = 0.0f;
    C2D_TextGetDimensions(&txt, scaleX, scaleY, &w, &h);
    float x = rightX - w;
    C2D_DrawText(&txt, C2D_WithColor, x + 1.0f, y + 1.0f, 0.5f, scaleX, scaleY, shadowColor);
    C2D_DrawText(&txt, C2D_WithColor, x, y, 0.5f, scaleX, scaleY, color);
}

void drawBadge(C2D_TextBuf buf, float x, float y, float w, float h,
               const char* label, u32 bgColor, u32 borderColor, u32 textColor) {
    drawPanel(x, y, w, h, 0.4f, bgColor, borderColor);
    C2D_Text txt;
    C2D_TextParse(&txt, buf, label);
    C2D_TextOptimize(&txt);
    float tw = 0.0f, th = 0.0f;
    C2D_TextGetDimensions(&txt, 0.40f, 0.40f, &tw, &th);
    float tx = x + (w - tw) * 0.5f;
    float ty = y + (h - th) * 0.5f;
    C2D_DrawText(&txt, C2D_WithColor, tx, ty, 0.5f, 0.40f, 0.40f, textColor);
}

static void drawTopBackdropAndHeader(UIShellContext& ctx,
                                     const char* headerTitle,
                                     const char* regionBadge,
                                     const char* sourceBadge,
                                     const char* modeBadge) {
    // Full-screen Reveria scenic art backdrop (falls back to flat sky if sheet unavailable)
    if (ctx.spriteSheet) {
        drawSpriteAt(ctx, sprites_top_bg_idx, 0.0f, 0.0f, 0.1f);
    } else {
        C2D_DrawRectSolid(0.0f, 0.0f, 0.1f, 400.0f, 240.0f, Theme::colBgTop());
        C2D_DrawRectSolid(0.0f, 224.0f, 0.12f, 400.0f, 16.0f, Theme::colMeadow());
    }

    // Translucent storybook header bar + crescent gold trim
    C2D_DrawRectSolid(0.0f, 0.0f, 0.2f, 400.0f, 32.0f, Theme::colHeader());
    C2D_DrawRectSolid(0.0f, 31.0f, 0.22f, 400.0f, 2.0f, Theme::colGold());
    C2D_DrawRectSolid(0.0f, 33.0f, 0.22f, 400.0f, 1.5f, Theme::colCardBorder());

    float titleX = 10.0f;
    if (ctx.spriteSheet) {
        drawSpriteAt(ctx, sprites_banner_emblem_idx, 7.0f, 4.0f, 0.35f);
        titleX = 35.0f;
    }

    drawTextShadowed(ctx.topBuf, headerTitle, titleX, 7.0f, 0.54f, 0.54f,
                     Theme::colTextLight(), Theme::colShadowDk());

    float rx = 394.0f;
    if (modeBadge && modeBadge[0]) {
        rx -= 68.0f;
        drawBadge(ctx.topBuf, rx, 6.0f, 66.0f, 20.0f, modeBadge,
                  Theme::colBadgeRo(), Theme::colGold(), Theme::colTextLight());
        rx -= 4.0f;
    }
    if (sourceBadge && sourceBadge[0]) {
        rx -= 58.0f;
        drawBadge(ctx.topBuf, rx, 6.0f, 56.0f, 20.0f, sourceBadge,
                  Theme::colCard(), Theme::colGold(), Theme::colTextDark());
        rx -= 4.0f;
    }
    if (regionBadge && regionBadge[0]) {
        rx -= 38.0f;
        drawBadge(ctx.topBuf, rx, 6.0f, 36.0f, 20.0f, regionBadge,
                  Theme::colGold(), Theme::colCardBorder(), Theme::colTextDark());
    }
}

void drawTopListFrame(UIShellContext& ctx,
                      const char* headerTitle,
                      const char* regionBadge,
                      const char* sourceBadge,
                      const char* modeBadge,
                      const std::vector<UIRow>& rows,
                      int cursorIndex,
                      int scrollOffset) {
    C2D_TargetClear(ctx.topTarget, Theme::colBgTop());
    C2D_SceneBegin(ctx.topTarget);
    C2D_TextBufClear(ctx.topBuf);

    drawTopBackdropAndHeader(ctx, headerTitle, regionBadge, sourceBadge, modeBadge);

    // Main storybook parchment card
    drawStorybookCard(10.0f, 40.0f, 380.0f, 188.0f, 0.25f, Theme::colCard(), Theme::colCardBorder());

    int total = (int)rows.size();
    int visible = (total - scrollOffset < MAX_VISIBLE_ROWS) ? (total - scrollOffset) : MAX_VISIBLE_ROWS;
    if (visible < 0) visible = 0;

    for (int i = 0; i < visible; i++) {
        int idx = scrollOffset + i;
        float ry = 46.0f + (float)i * 22.0f;
        bool sel = (idx == cursorIndex);
        if (sel) {
            C2D_DrawRectSolid(15.0f, ry, 0.30f, 370.0f, 20.0f, Theme::colGold());
            C2D_DrawRectSolid(16.0f, ry + 1.0f, 0.31f, 368.0f, 18.0f, Theme::colRowSel());
            if (ctx.spriteSheet) {
                drawSpriteAt(ctx, sprites_cursor_pointer_idx, 18.0f, ry + 2.0f, 0.42f);
            } else {
                C2D_DrawRectSolid(16.0f, ry, 0.32f, 4.0f, 20.0f, Theme::colGold());
            }
        }

        float labelX = 36.0f;
        int spIdx = iconIdToSpriteIdx(rows[idx].icon);
        if (ctx.spriteSheet && spIdx >= 0) {
            drawSpriteAt(ctx, spIdx, 36.0f, ry + 2.0f, 0.42f);
            labelX = 56.0f;
        }

        drawTextShadowed(ctx.topBuf, rows[idx].label, labelX, ry + 3.0f, 0.45f, 0.45f,
                         Theme::colTextDark(), Theme::colShadowLt());
        if (rows[idx].value[0]) {
            u32 vcol = rows[idx].valueColor ? rows[idx].valueColor : Theme::colTextDark();
            drawTextRight(ctx.topBuf, rows[idx].value, 379.0f, ry + 3.0f, 0.45f, 0.45f,
                          vcol, Theme::colShadowLt());
        }
    }

    if (total > MAX_VISIBLE_ROWS) {
        char scBuf[24];
        snprintf(scBuf, sizeof(scBuf), "%d / %d", cursorIndex + 1, total);
        drawBadge(ctx.topBuf, 336.0f, 224.0f, 54.0f, 15.0f, scBuf,
                  Theme::colHeader(), Theme::colGold(), Theme::colTextLight());
    }
}

void drawTopDetailCardFrame(UIShellContext& ctx,
                            const char* headerTitle,
                            const char* regionBadge,
                            const char* sourceBadge,
                            const char* modeBadge,
                            const char* cardTitle,
                            const char* subtitleText,
                            const char* bodyText,
                            bool warningStyle) {
    C2D_TargetClear(ctx.topTarget, Theme::colBgTop());
    C2D_SceneBegin(ctx.topTarget);
    C2D_TextBufClear(ctx.topBuf);

    drawTopBackdropAndHeader(ctx, headerTitle, regionBadge, sourceBadge, modeBadge);

    u32 fill = warningStyle ? Theme::colErrorBg() : Theme::colCard();
    u32 border = warningStyle ? Theme::colCrimson() : Theme::colCardBorder();
    drawStorybookCard(14.0f, 46.0f, 372.0f, 178.0f, 0.25f, fill, border);

    float titleX = 28.0f;
    if (ctx.spriteSheet) {
        int spIdx = warningStyle ? sprites_alert_shield_idx : sprites_icon_backup_idx;
        drawSpriteAt(ctx, spIdx, 26.0f, 56.0f, 0.42f);
        titleX = warningStyle ? 56.0f : 48.0f;
    }

    drawTextShadowed(ctx.topBuf, cardTitle ? cardTitle : "", titleX, 58.0f, 0.54f, 0.54f,
                     warningStyle ? Theme::colCrimson() : Theme::colTextDark(),
                     Theme::colShadowLt());

    if (subtitleText && subtitleText[0]) {
        drawTextShadowed(ctx.topBuf, subtitleText, 28.0f, 84.0f, 0.43f, 0.43f,
                         Theme::colTextMuted(), Theme::colShadowLt());
    }

    if (bodyText && bodyText[0]) {
        C2D_Text txt;
        C2D_TextParse(&txt, ctx.topBuf, bodyText);
        C2D_TextOptimize(&txt);
        C2D_DrawText(&txt, C2D_WithColor | C2D_WordWrap, 28.0f, 108.0f, 0.5f,
                     0.45f, 0.45f, Theme::colTextDark(), 344.0f);
    }
}

void drawTopValueEditorFrame(UIShellContext& ctx,
                             const char* headerTitle,
                             const char* regionBadge,
                             const char* sourceBadge,
                             UIIconId fieldIcon,
                             const char* fieldTitle,
                             const char* capSubtitle,
                             const char* currentValStr,
                             const char* newValStr,
                             const char* stepStr,
                             const char* noteText) {
    C2D_TargetClear(ctx.topTarget, Theme::colBgTop());
    C2D_SceneBegin(ctx.topTarget);
    C2D_TextBufClear(ctx.topBuf);

    drawTopBackdropAndHeader(ctx, headerTitle, regionBadge, sourceBadge, "EDIT");
    drawStorybookCard(14.0f, 44.0f, 372.0f, 182.0f, 0.25f, Theme::colCard(), Theme::colCardBorder());

    float titleX = 28.0f;
    int spIdx = iconIdToSpriteIdx(fieldIcon);
    if (ctx.spriteSheet && spIdx >= 0) {
        drawSpriteAt(ctx, spIdx, 26.0f, 55.0f, 0.42f);
        titleX = 48.0f;
    }

    drawTextShadowed(ctx.topBuf, fieldTitle ? fieldTitle : "", titleX, 54.0f, 0.54f, 0.54f,
                     Theme::colTextDark(), Theme::colShadowLt());
    if (capSubtitle && capSubtitle[0]) {
        drawTextShadowed(ctx.topBuf, capSubtitle, 28.0f, 76.0f, 0.41f, 0.41f,
                         Theme::colTextMuted(), Theme::colShadowLt());
    }

    // Current value box (left)
    drawPanel(26.0f, 96.0f, 166.0f, 52.0f, 0.32f, Theme::colCard(), Theme::colCardBorder());
    drawTextShadowed(ctx.topBuf, "Current Value", 36.0f, 102.0f, 0.40f, 0.40f,
                     Theme::colTextMuted(), Theme::colShadowLt());
    drawTextShadowed(ctx.topBuf, currentValStr ? currentValStr : "0", 36.0f, 121.0f, 0.56f, 0.56f,
                     Theme::colTextDark(), Theme::colShadowLt());

    // New value box (right, sunlit butter-gold highlight)
    drawPanel(208.0f, 96.0f, 166.0f, 52.0f, 0.32f, Theme::colRowSel(), Theme::colGold());
    drawTextShadowed(ctx.topBuf, "New Value", 218.0f, 102.0f, 0.40f, 0.40f,
                     Theme::colHeader(), Theme::colShadowLt());
    drawTextShadowed(ctx.topBuf, newValStr ? newValStr : "0", 218.0f, 121.0f, 0.56f, 0.56f,
                     Theme::colOkGreen(), Theme::colShadowLt());

    // Step size badge bar
    drawPanel(26.0f, 156.0f, 348.0f, 24.0f, 0.32f, Theme::colHeader(), Theme::colGold());
    drawTextShadowed(ctx.topBuf, stepStr ? stepStr : "Step: +/- 1000", 36.0f, 161.0f, 0.43f, 0.43f,
                     Theme::colTextLight(), Theme::colShadowDk());

    // Helpful safety note at bottom of card
    if (noteText && noteText[0]) {
        drawTextShadowed(ctx.topBuf, noteText, 28.0f, 190.0f, 0.40f, 0.40f,
                         Theme::colTextMuted(), Theme::colShadowLt());
    }
}

void drawTopRefusalFrame(UIShellContext& ctx,
                         const char* headerTitle,
                         const char* sourceText,
                         const char* reasonText) {
    drawTopDetailCardFrame(ctx, headerTitle, "SAFE", "BLOCKED", "READ-ONLY",
                           "Save Not Loaded", sourceText, reasonText, true);
}

void drawBottomFrame(UIShellContext& ctx,
                     const char* statusTitle,
                     const char* hintText,
                     const char* toastText,
                     const TouchButton* buttons,
                     int buttonCount) {
    C2D_TargetClear(ctx.bottomTarget, Theme::colBgBot());
    C2D_SceneBegin(ctx.bottomTarget);
    C2D_TextBufClear(ctx.bottomBuf);

    // Quilted honey-gold diamond-checker backdrop
    if (ctx.spriteSheet) {
        drawSpriteAt(ctx, sprites_bottom_bg_idx, 0.0f, 0.0f, 0.1f);
    }

    // Storybook header bar
    C2D_DrawRectSolid(0.0f, 0.0f, 0.2f, 320.0f, 28.0f, Theme::colHeader());
    C2D_DrawRectSolid(0.0f, 27.0f, 0.22f, 320.0f, 2.0f, Theme::colGold());
    C2D_DrawRectSolid(0.0f, 29.0f, 0.22f, 320.0f, 1.5f, Theme::colCardBorder());
    drawTextShadowed(ctx.bottomBuf, statusTitle ? statusTitle : "Fantasy Life Save Editor",
                     10.0f, 6.0f, 0.48f, 0.48f, Theme::colTextLight(), Theme::colShadowDk());

    // Info parchment card
    drawStorybookCard(10.0f, 38.0f, 300.0f, 134.0f, 0.25f, Theme::colCard(), Theme::colCardBorder());

    if (hintText && hintText[0]) {
        C2D_Text txt;
        C2D_TextParse(&txt, ctx.bottomBuf, hintText);
        C2D_TextOptimize(&txt);
        C2D_DrawText(&txt, C2D_WithColor | C2D_WordWrap, 20.0f, 48.0f, 0.5f,
                     0.45f, 0.45f, Theme::colTextDark(), 280.0f);
    }

    if (toastText && toastText[0]) {
        drawPanel(16.0f, 136.0f, 288.0f, 28.0f, 0.35f, Theme::colRowSel(), Theme::colGold());
        drawTextShadowed(ctx.bottomBuf, toastText, 24.0f, 143.0f, 0.41f, 0.41f,
                         Theme::colTextDark(), Theme::colShadowLt());
    }

    for (int i = 0; i < buttonCount; i++) {
        const TouchButton& b = buttons[i];
        // Tactile storybook button with drop shadow + gold inner trim
        C2D_DrawRectSolid(b.x + 2.0f, b.y + 2.0f, 0.32f, b.w, b.h, Theme::colCardShadow());
        drawPanel(b.x, b.y, b.w, b.h, 0.35f, b.bgColor, b.borderColor);
        C2D_Text txt;
        C2D_TextParse(&txt, ctx.bottomBuf, b.label);
        C2D_TextOptimize(&txt);
        float tw = 0.0f, th = 0.0f;
        C2D_TextGetDimensions(&txt, 0.45f, 0.45f, &tw, &th);
        C2D_DrawText(&txt, C2D_WithColor,
                     b.x + (b.w - tw) * 0.5f,
                     b.y + (b.h - th) * 0.5f,
                     0.5f, 0.45f, 0.45f, b.textColor);
    }
}

#endif
