#include "ui_shell.h"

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

void initServices(UIShellContext& ctx) {
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();

    ctx.topTarget    = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    ctx.bottomTarget = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    ctx.topBuf       = C2D_TextBufNew(4096);
    ctx.bottomBuf    = C2D_TextBufNew(2048);
    ctx.romfsMounted = R_SUCCEEDED(romfsInit());
}

void exitServices(UIShellContext& ctx) {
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
    C2D_TextGetDimensions(&txt, 0.42f, 0.42f, &tw, &th);
    float tx = x + (w - tw) * 0.5f;
    float ty = y + (h - th) * 0.5f;
    C2D_DrawText(&txt, C2D_WithColor, tx, ty, 0.5f, 0.42f, 0.42f, textColor);
}

static void drawTopHeader(UIShellContext& ctx,
                          const char* headerTitle,
                          const char* regionBadge,
                          const char* sourceBadge,
                          bool readOnlyBadge) {
    // Reveria sky + meadow bottom strip
    C2D_DrawRectSolid(0.0f, 0.0f, 0.1f, 400.0f, 240.0f, Theme::colBgTop());
    C2D_DrawRectSolid(0.0f, 224.0f, 0.12f, 400.0f, 16.0f, Theme::colMeadow());

    // Header bar + crescent gold trim
    C2D_DrawRectSolid(0.0f, 0.0f, 0.2f, 400.0f, 32.0f, Theme::colHeader());
    C2D_DrawRectSolid(0.0f, 32.0f, 0.22f, 400.0f, 3.0f, Theme::colGold());

    drawTextShadowed(ctx.topBuf, headerTitle, 10.0f, 7.0f, 0.56f, 0.56f,
                     Theme::colTextLight(), Theme::colShadowDk());

    float rx = 394.0f;
    if (readOnlyBadge) {
        rx -= 68.0f;
        drawBadge(ctx.topBuf, rx, 6.0f, 66.0f, 20.0f, "READ-ONLY",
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
                      bool readOnlyBadge,
                      const std::vector<UIRow>& rows,
                      int cursorIndex,
                      int scrollOffset) {
    C2D_TargetClear(ctx.topTarget, Theme::colBgTop());
    C2D_SceneBegin(ctx.topTarget);
    C2D_TextBufClear(ctx.topBuf);

    drawTopHeader(ctx, headerTitle, regionBadge, sourceBadge, readOnlyBadge);

    // Main parchment card
    drawPanel(10.0f, 42.0f, 380.0f, 188.0f, 0.25f, Theme::colCard(), Theme::colCardBorder());

    int total = (int)rows.size();
    int visible = (total - scrollOffset < MAX_VISIBLE_ROWS) ? (total - scrollOffset) : MAX_VISIBLE_ROWS;
    if (visible < 0) visible = 0;

    for (int i = 0; i < visible; i++) {
        int idx = scrollOffset + i;
        float ry = 48.0f + (float)i * 22.0f;
        bool sel = (idx == cursorIndex);
        if (sel) {
            C2D_DrawRectSolid(14.0f, ry, 0.3f, 372.0f, 20.0f, Theme::colRowSel());
            C2D_DrawRectSolid(14.0f, ry, 0.32f, 4.0f, 20.0f, Theme::colGold());
        }
        drawTextShadowed(ctx.topBuf, rows[idx].label, 24.0f, ry + 3.0f, 0.46f, 0.46f,
                         Theme::colTextDark(), Theme::colShadowLt());
        if (rows[idx].value[0]) {
            u32 vcol = rows[idx].valueColor ? rows[idx].valueColor : Theme::colTextDark();
            drawTextRight(ctx.topBuf, rows[idx].value, 380.0f, ry + 3.0f, 0.46f, 0.46f,
                          vcol, Theme::colShadowLt());
        }
    }

    if (total > MAX_VISIBLE_ROWS) {
        char scBuf[24];
        snprintf(scBuf, sizeof(scBuf), "%d / %d", cursorIndex + 1, total);
        drawTextRight(ctx.topBuf, scBuf, 386.0f, 226.0f, 0.40f, 0.40f,
                      Theme::colTextLight(), Theme::colShadowDk());
    }
}

void drawTopRefusalFrame(UIShellContext& ctx,
                         const char* headerTitle,
                         const char* sourceText,
                         const char* reasonText) {
    C2D_TargetClear(ctx.topTarget, Theme::colBgTop());
    C2D_SceneBegin(ctx.topTarget);
    C2D_TextBufClear(ctx.topBuf);

    drawTopHeader(ctx, headerTitle, "SAFE", "BLOCKED", true);
    drawPanel(14.0f, 48.0f, 372.0f, 174.0f, 0.25f, Theme::colErrorBg(), Theme::colCrimson());

    drawTextShadowed(ctx.topBuf, "Save Not Loaded", 26.0f, 58.0f, 0.56f, 0.56f,
                     Theme::colCrimson(), Theme::colShadowLt());
    if (sourceText && sourceText[0]) {
        drawTextShadowed(ctx.topBuf, sourceText, 26.0f, 84.0f, 0.44f, 0.44f,
                         Theme::colTextMuted(), Theme::colShadowLt());
    }
    if (reasonText && reasonText[0]) {
        C2D_Text txt;
        C2D_TextParse(&txt, ctx.topBuf, reasonText);
        C2D_TextOptimize(&txt);
        C2D_DrawText(&txt, C2D_WithColor | C2D_WordWrap, 26.0f, 110.0f, 0.5f,
                     0.46f, 0.46f, Theme::colTextDark(), 346.0f);
    }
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

    // Subtle honey-gold header bar
    C2D_DrawRectSolid(0.0f, 0.0f, 0.2f, 320.0f, 28.0f, Theme::colHeader());
    C2D_DrawRectSolid(0.0f, 28.0f, 0.22f, 320.0f, 3.0f, Theme::colGold());
    drawTextShadowed(ctx.bottomBuf, statusTitle ? statusTitle : "Fantasy Life Save Editor",
                     10.0f, 6.0f, 0.50f, 0.50f, Theme::colTextLight(), Theme::colShadowDk());

    // Info parchment card
    drawPanel(10.0f, 38.0f, 300.0f, 134.0f, 0.25f, Theme::colCard(), Theme::colCardBorder());

    if (hintText && hintText[0]) {
        C2D_Text txt;
        C2D_TextParse(&txt, ctx.bottomBuf, hintText);
        C2D_TextOptimize(&txt);
        C2D_DrawText(&txt, C2D_WithColor | C2D_WordWrap, 20.0f, 48.0f, 0.5f,
                     0.46f, 0.46f, Theme::colTextDark(), 280.0f);
    }

    if (toastText && toastText[0]) {
        drawPanel(16.0f, 136.0f, 288.0f, 28.0f, 0.35f, Theme::colRowSel(), Theme::colGold());
        drawTextShadowed(ctx.bottomBuf, toastText, 24.0f, 143.0f, 0.42f, 0.42f,
                         Theme::colTextDark(), Theme::colShadowLt());
    }

    for (int i = 0; i < buttonCount; i++) {
        const TouchButton& b = buttons[i];
        drawPanel(b.x, b.y, b.w, b.h, 0.35f, b.bgColor, b.borderColor);
        C2D_Text txt;
        C2D_TextParse(&txt, ctx.bottomBuf, b.label);
        C2D_TextOptimize(&txt);
        float tw = 0.0f, th = 0.0f;
        C2D_TextGetDimensions(&txt, 0.46f, 0.46f, &tw, &th);
        C2D_DrawText(&txt, C2D_WithColor,
                     b.x + (b.w - tw) * 0.5f,
                     b.y + (b.h - th) * 0.5f,
                     0.5f, 0.46f, 0.46f, b.textColor);
    }
}

#endif
