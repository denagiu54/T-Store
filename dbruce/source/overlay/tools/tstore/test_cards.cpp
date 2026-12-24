#include "../../src/core/dbruce_ui_layout.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

int main() {
    auto target = dbruce_ui::grid(320,170,30);
    assert(target.cols == 3 && target.rows == 3 && target.capacity() == 9);
    assert(target.first(8) == 0 && target.first(9) == 9);
    assert(target.pages(17) == 2 && target.pages(18) == 2 && target.pages(19) == 3);
    for (auto size : {128,170,240,320,480}) {
        for (auto height : {128,135,170,240,320}) {
            auto g = dbruce_ui::grid(size,height,30);
            assert(g.cols >= 1 && g.cols <= 3 && g.rows >= 1 && g.rows <= 3);
            assert(g.x >= 0 && g.y >= 30 && g.cellW > 0 && g.cellH > 0);
            assert(g.x + g.cols*g.cellW <= size);
            assert(g.y + g.rows*g.cellH <= g.footerY);
            for (int count=1;count<65;++count) {
                for (int i=0;i<count;++i) {
                    int start=g.first(i);
                    assert(start>=0 && start<=i && i<start+g.capacity());
                    assert(start/g.capacity()<g.pages(count));
                }
            }
        }
    }
    std::puts("Dbruce cards: 3x3 target, 8/9 page transition, partial pages and portrait/landscape bounds passed.");
}
