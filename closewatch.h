// Notices a game or app closed outside Orbita (the PS quick menu), to bring Orbita back
#pragma once
#include <stdint.h>
#include <set>
#include <string>

#define CLOSE_WAIT_US 1500000 // the system finishes closing first

struct CloseWatch {
    std::set<std::string> open; // titles seen last time
    uint64_t due = 0;           // when to open Orbita; 0: nothing to do
    // "now_open": games and apps running, Orbita and system titles left out.
    // "front": Orbita is on screen. True once, when Orbita should be opened.
    bool closed(const std::set<std::string> &now_open, bool front, uint64_t now) {
        bool gone = false, added = false;
        for (auto &id : open) gone = gone || !now_open.count(id);
        for (auto &id : now_open) added = added || !open.count(id);
        open = now_open;
        if (added || front) due = 0; // another title is starting, or we are there already
        else if (gone) due = now + CLOSE_WAIT_US;
        if (!due || now < due) return false;
        due = 0;
        return true;
    }
    void forget() { open.clear(), due = 0; } // after rest mode
};
