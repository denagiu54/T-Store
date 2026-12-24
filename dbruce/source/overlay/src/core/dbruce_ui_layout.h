/* SPDX-License-Identifier: AGPL-3.0-or-later */
#pragma once

namespace dbruce_ui {
struct Grid {
    int x, y, cellW, cellH, cols, rows, footerY;
    int capacity() const { return cols * rows; }
    int first(int index) const { return (index / capacity()) * capacity(); }
    int pages(int count) const { return (count + capacity() - 1) / capacity(); }
};
inline Grid grid(int width, int height, int statusHeight) {
    const int margin = 6;
    const int footer = 15;
    int availableW = width - margin * 2;
    int availableH = height - statusHeight - footer - 4;
    if (availableW < 1) availableW = 1;
    if (availableH < 1) availableH = 1;
    int cols = availableW >= 240 ? 3 : availableW >= 150 ? 2 : 1;
    int rows = availableH / 32;
    if (rows < 1) rows = 1;
    if (rows > 3) rows = 3;
    return {margin, statusHeight + 2, availableW / cols, availableH / rows,
            cols, rows, height - footer};
}
}
