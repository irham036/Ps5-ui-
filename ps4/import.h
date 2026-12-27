// Copies the PS4 home screen folders into Orbita. app.db is only read, never changed.
#pragma once
#include "details.h"
#include "folders.h"
#define APP_DB "/system_data/priv/mms/app.db"

// in-memory copy, the same way the trophy database is read
static sqlite3 *openAppDb() {
    uint64_t size = fileSize(APP_DB);
    unsigned char *data = size > 20 ? (unsigned char *)sqlite3_malloc64(size) : 0;
    FILE *f = data ? fopen(APP_DB, "rb") : 0;
    bool ok = f && fread(data, 1, size, f) == size;
    if (f) fclose(f);
    if (!ok) return sqlite3_free(data), nullptr;
    data[18] = data[19] = 1;
    sqlite3 *db = 0;
    sqlite3_open(":memory:", &db);
    if (sqlite3_deserialize(db, "main", data, size, size, SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_READONLY) != SQLITE_OK)
        return sqlite3_close(db), nullptr;
    return db;
}
// PS4 folders of this user that hold at least one installed title; false if the database cannot be read
static bool readPs4Folders(int user, const std::set<std::string> &installed, std::vector<Folder> &out) {
    pthread_mutex_lock(&trophyLock); // SQLite is built single-threaded
    sqlite3 *db = openAppDb();
    sqlite3_stmt *s = 0;
    char q[320];
    snprintf(q, sizeof(q), // one table per user; a title inside a folder points to it with parentFolderId
             "SELECT c.parentFolderId, c.titleId, f.titleName FROM tbl_appbrowse_%010d c "
             "LEFT JOIN tbl_appbrowse_%010d f ON f.titleId = c.parentFolderId "
             "WHERE c.parentFolderId <> '' ORDER BY c.parentFolderId", user, user);
    bool ok = db && sqlite3_prepare_v2(db, q, -1, &s, 0) == SQLITE_OK;
    if (ok) {
        std::string last;
        Folder d;
        int number = 0, r;
        auto flush = [&] { if (!d.ids.empty()) out.push_back(d); };
        while ((r = sqlite3_step(s)) == SQLITE_ROW) {
            std::string parent = column(s, 0), id = column(s, 1), name = column(s, 2);
            if (parent != last) {
                flush();
                last = parent;
                for (auto &c : name)
                    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
                if (name.empty()) name = tr("PS4 folder ", "Папка PS4 ") + std::to_string(number + 1);
                number++;
                d = Folder{name, {}};
            }
            if (installed.count(id)) d.ids.insert(id);
        }
        flush();
        ok = r == SQLITE_DONE;
    }
    sqlite3_finalize(s);
    sqlite3_close(db);
    pthread_mutex_unlock(&trophyLock);
    return ok;
}
// adds them to Orbita's folders: a folder with the same name is reused, nothing else is removed
static int mergeFolders(std::vector<Folder> &folders, const std::vector<Folder> &ps4) {
    for (auto &from : ps4) {
        int to = -1;
        for (int i = 0; i < (int)folders.size(); i++)
            if (folders[i].name == from.name) to = i;
        if (to < 0) to = folders.size(), folders.push_back({from.name, {}});
        for (auto &id : from.ids) { // an item sits in one folder only
            for (auto &d : folders) d.ids.erase(id);
            folders[to].ids.insert(id);
        }
    }
    return ps4.size();
}
