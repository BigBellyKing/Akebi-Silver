#pragma once

namespace core::ui::menu
{

    bool isOpen();
    void setOpen(bool open);
    void toggle();

    void draw();
    void drawStatusOverlay();
    void drawFpsOverlay();

} // namespace core::ui::menu
