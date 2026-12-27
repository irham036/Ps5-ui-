// Tells a tap of the PS button from holding it (the system's quick menu)
#pragma once
#include <stdint.h>

#define PS_HOLD_US 450000 // held this long or longer: not a tap

struct PsButton {
    bool down = false, spoiled = false;
    uint64_t since = 0;
    // call every turn; true once, when a short press is released
    bool tap(bool connected, bool pressed, uint64_t now) {
        if (!connected) { // a lost reading is not a release
            if (down) spoiled = true;
            return false;
        }
        if (pressed) {
            if (!down) down = true, spoiled = false, since = now;
            else if (now - since >= PS_HOLD_US) spoiled = true;
            return false;
        }
        const bool result = down && !spoiled && now - since < PS_HOLD_US;
        down = spoiled = false;
        return result;
    }
    void forget() { spoiled = down; } // after rest mode: wait for a fresh press
};
