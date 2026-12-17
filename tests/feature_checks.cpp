#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "core/cursor_restore.h"

#include <cassert>
#include <iostream>

int main()
{
    const RECT game{100, 200, 1100, 800};
    const RECT center{599, 499, 601, 501};
    const RECT desktop{-1920, 0, 1920, 1080};
    core::input::CursorRestore cursor;
    cursor.remember(&desktop, game);
    assert(cursor.restore(game)->left == 100);
    cursor.remember(&center, game);
    assert(cursor.restore(game)->bottom == 501);
    assert(cursor.restore({-1100, 0, -100, 600})->left == -601);
    assert(cursor.restore({0, 0, 1600, 900})->right == 1600);
    assert(!cursor.restore({}));
    cursor.remember(nullptr, game);
    assert(!cursor.restore(game));
    cursor.position = POINT{600, 500};
    assert(cursor.restore(game)->right == 1100);
    std::cout << "Cursor checks passed.\n";
}
