#pragma once

namespace ui::search_touch {

struct Activation {
    bool armed = false;

    bool update(bool down, bool released, bool inside) {
        if (down && inside) armed = true;
        if (released) {
            const bool activate = armed && inside;
            armed = false;
            return activate;
        }
        if (!down) armed = false;
        return false;
    }
};

} // namespace ui::search_touch
