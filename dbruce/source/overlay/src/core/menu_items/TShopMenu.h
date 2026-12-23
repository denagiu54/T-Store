/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once
#include <MenuItemInterface.h>
#include "modules/bjs_interpreter/interpreter.h"

// Original Dbruce storefront icon. Uses the user's current theme colours.
class TShopMenu : public MenuItemInterface {
public:
    TShopMenu() : MenuItemInterface("T-Shop") {}
    void optionsMenu() override {
        if (interpreter_state >= 0) {
            displayError("Close the running JS app first");
            return;
        }
        run_tstore();
    }
    bool hasTheme() override { return false; }
    const String &themePath() override { static const String empty; return empty; }
    void drawIcon(float scale) override {
        clearIconArea();
        const int w = max(12, int(56 * scale));
        const int h = max(10, int(44 * scale));
        const int x = iconCenterX - w / 2;
        const int y = iconCenterY - h / 2;
        const uint16_t color = bruceConfig.priColor;
        tft.drawRoundRect(x, y, w, h, max(2, int(4 * scale)), color);
        tft.drawLine(x, y + h / 4, x + w - 1, y + h / 4, color);
        tft.drawLine(iconCenterX, y + h / 3, iconCenterX, y + h * 3 / 4, color);
        tft.drawLine(iconCenterX, y + h * 3 / 4, iconCenterX - w / 7, y + h / 2, color);
        tft.drawLine(iconCenterX, y + h * 3 / 4, iconCenterX + w / 7, y + h / 2, color);
    }
};
