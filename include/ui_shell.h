#pragma once

#include "fantasy_life_save.h"

struct TouchButton {
    float x, y, w, h;
    u32 keyMask;
    const char* label;
    u32 bgColor;
    u32 borderColor;
    u32 textColor;
};

static const int MAX_VISIBLE_ROWS = 8;

enum UIIconId {
    ICON_NONE = -1,
    ICON_DOSH = 0,
    ICON_EXP,
    ICON_STARS,
    ICON_LIFE,
    ICON_BACKUP,
    ICON_RESTORE,
    ICON_FILES,
    ICON_SLOT,
    ICON_OK,
    ICON_ALERT
};

u32 hitTestTouchButtons(const touchPosition& touch, const TouchButton* buttons, int buttonCount);
void adjustListNav(u32 kDown, int totalItems, int& cursorIndex, int& scrollOffset);

#ifndef HOST_TEST
#include <3ds.h>
#include <citro2d.h>

// Fantasy Life (3DS) Storybook Palette (Reveria Sky + Parchment Gold + Wood-Brown)
namespace Theme {
    inline u32 colBgTop()      { return C2D_Color32(100, 188, 238, 255); } // Reveria azure sky
    inline u32 colMeadow()     { return C2D_Color32(114, 194, 92,  255); } // Rolling green hills accent
    inline u32 colBgBot()      { return C2D_Color32(235, 184, 68,  255); } // In-game honey-gold menu
    inline u32 colHeader()     { return C2D_Color32(31,  104, 146, 238); } // Storybook sky-teal
    inline u32 colGold()       { return C2D_Color32(245, 178, 42,  255); } // Crescent gold
    inline u32 colGoldLight()  { return C2D_Color32(255, 226, 128, 255); } // Warm gold highlight
    inline u32 colCrimson()    { return C2D_Color32(198, 62,  48,  255); } // Alert crimson
    inline u32 colCard()       { return C2D_Color32(253, 246, 224, 242); } // Warm cream parchment
    inline u32 colCardShadow() { return C2D_Color32(42,  24,  8,   88);  } // Soft drop shadow
    inline u32 colCardBorder() { return C2D_Color32(124, 77,  30,  255); } // Storybook wood-brown
    inline u32 colRowSel()     { return C2D_Color32(255, 234, 154, 255); } // Sunlit butter-gold
    inline u32 colTextDark()   { return C2D_Color32(58,  35,  16,  255); } // Rich espresso
    inline u32 colTextLight()  { return C2D_Color32(255, 252, 242, 255); } // Cream white
    inline u32 colTextMuted()  { return C2D_Color32(128, 96,  64,  255); } // Warm muted brown
    inline u32 colShadowLt()   { return C2D_Color32(255, 255, 255, 160); }
    inline u32 colShadowDk()   { return C2D_Color32(16,  48,  68,  210); }
    inline u32 colErrorBg()    { return C2D_Color32(254, 236, 230, 246); }
    inline u32 colOkGreen()    { return C2D_Color32(42,  138, 72,  255); }
    inline u32 colBadgeRo()    { return C2D_Color32(84,  62,  40,  255); }
}

struct UIRow {
    char label[64];
    char value[48];
    u32 valueColor;
    UIIconId icon;

    UIRow() : valueColor(0), icon(ICON_NONE) {
        label[0] = '\0';
        value[0] = '\0';
    }
};

struct UIShellContext {
    C3D_RenderTarget* topTarget;
    C3D_RenderTarget* bottomTarget;
    C2D_TextBuf topBuf;
    C2D_TextBuf bottomBuf;
    C2D_SpriteSheet spriteSheet;
    bool romfsMounted;
};

void initServices(UIShellContext& ctx);
void exitServices(UIShellContext& ctx);

void drawPanel(float x, float y, float w, float h, float z, u32 fillColor, u32 borderColor);
void drawStorybookCard(float x, float y, float w, float h, float z, u32 fillColor, u32 borderColor);
void drawBadge(C2D_TextBuf buf, float x, float y, float w, float h,
               const char* label, u32 bgColor, u32 borderColor, u32 textColor);
void drawTextShadowed(C2D_TextBuf buf, const char* str, float x, float y,
                      float scaleX, float scaleY, u32 color, u32 shadowColor);
void drawTextRight(C2D_TextBuf buf, const char* str, float rightX, float y,
                   float scaleX, float scaleY, u32 color, u32 shadowColor);

void drawTopListFrame(UIShellContext& ctx,
                      const char* headerTitle,
                      const char* regionBadge,
                      const char* sourceBadge,
                      const char* modeBadge,
                      const std::vector<UIRow>& rows,
                      int cursorIndex,
                      int scrollOffset);

void drawTopDetailCardFrame(UIShellContext& ctx,
                            const char* headerTitle,
                            const char* regionBadge,
                            const char* sourceBadge,
                            const char* modeBadge,
                            const char* cardTitle,
                            const char* subtitleText,
                            const char* bodyText,
                            bool warningStyle);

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
                             const char* noteText);

void drawTopRefusalFrame(UIShellContext& ctx,
                         const char* headerTitle,
                         const char* sourceText,
                         const char* reasonText);

void drawBottomFrame(UIShellContext& ctx,
                     const char* statusTitle,
                     const char* hintText,
                     const char* toastText,
                     const TouchButton* buttons,
                     int buttonCount);
#endif
