// Newly installed games and apps go to the front of the home row
#pragma once
#include <set>
#include <map>
#include "extra.h"
#define KNOWN "/user/data/ifps5_known.txt" // one title per line: id, then i (internal) or e (external)

// remembers every title seen for the first time as if it had just been launched
static void noteNew(const std::vector<ui::Game> &all, bool externalPresent) {
    std::map<std::string, char> old, now;
    FILE *f = fopen(KNOWN, "r");
    const bool first = !f; // nothing to compare with yet: keep the current order
    char id[16], where;
    while (f && fscanf(f, "%15s %c", id, &where) == 2) old[id] = where;
    if (f) fclose(f);
    for (auto &g : all) {
        if (!first && !old.count(g.id)) {
            if (!g.icon) continue; // still installing: take it next time
            remember(g.id);
        }
        now[g.id] = g.meta.find("external") != std::string::npos ? 'e' : 'i';
    }
    if (!externalPresent) // an unplugged drive does not make its games new again
        for (auto &k : old)
            if (k.second == 'e') now.insert(k);
    if (now == old) return;
    f = fopen(KNOWN ".tmp", "w");
    if (!f) return;
    for (auto &k : now) fprintf(f, "%s %c\n", k.first.c_str(), k.second);
    if (fclose(f) == 0) rename(KNOWN ".tmp", KNOWN);
}
static bool externalPresent() {
    DIR *d = opendir("/mnt/ext0/user/app");
    if (d) closedir(d);
    return d != 0;
}
// titles installed while Orbita is running; only new ones are loaded
static std::vector<ui::Game> findInstalled(const std::vector<ui::Game> &all) {
    std::set<std::string> have;
    for (auto &g : all) have.insert(g.id);
    std::vector<ui::Game> out;
    const char *places[][2] = {{"/user/app", "/user/appmeta/"}, {"/mnt/ext0/user/app", "/user/appmeta/external/"}};
    for (auto &place : places) {
        DIR *d = opendir(place[0]);
        if (!d) continue;
        while (dirent *e = readdir(d)) {
            std::string id = e->d_name, dir = place[1] + id;
            if (id.size() != 9 || id == APP_ID || have.count(id)) continue;
            char key[16];
            snprintf(key, sizeof(key), "TITLE_%02d", g_language);
            std::string name = g_language >= 0 ? sfoGet(dir + "/param.sfo", key) : "";
            if (name.empty()) name = sfoGet(dir + "/param.sfo", "TITLE");
            if (name.empty()) continue; // the system has not written its data yet
            uint32_t *icon = image(dir + "/icon0.png", 220, 220);
            if (!icon) continue;
            out.push_back({id, name, dir, icon});
            have.insert(id);
        }
        closedir(d);
    }
    return out;
}
