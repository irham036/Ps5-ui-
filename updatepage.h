// The update screen: version, "what's new" from the GitHub release, download and how to install
#pragma once
#include "ui.h"

// what the screen shows; copied from the background check on the main thread
struct UpdateView {
    std::string latest, notes, url, sha, failed; // failed: code of an unsuccessful check
    bool newer = false, checking = false;
};

static std::vector<std::string> wrapText(FT_Face f, int size, const std::string &s, int max) {
    std::vector<std::string> lines;
    size_t p = 0;
    while (p <= s.size()) {
        size_t end = s.find('\n', p);
        if (end == std::string::npos) end = s.size();
        std::string line;
        for (size_t i = p; i < end;) {
            size_t next = s.find(' ', i);
            if (next == std::string::npos || next > end) next = end;
            std::string word = s.substr(i, next - i);
            std::string joined = line.empty() ? word : line + " " + word;
            if (ui::width(f, size, joined) <= max) line = joined;
            else {
                if (!line.empty()) lines.push_back(line), line.clear();
                while (ui::width(f, size, word) > max) { // a long link: cut between letters
                    size_t cut = word.size();
                    do {
                        cut--;
                        while (cut && (word[cut] & 0xc0) == 0x80) cut--;
                    } while (cut && ui::width(f, size, word.substr(0, cut)) > max);
                    if (!cut) break;
                    lines.push_back(word.substr(0, cut)), word.erase(0, cut);
                }
                line = word;
            }
            i = next + 1;
        }
        lines.push_back(line);
        p = end + 1;
    }
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    return lines;
}

// scroll is kept inside the text here, where the number of lines is known
static void drawUpdate(uint32_t *fb, FT_Face f, const uint32_t *base, const UpdateView &v, int download, int percent, int error,
                       const std::string &saved, int &scroll, bool cancelling = false) {
    using namespace ui;
    memcpy(fb, base, W * H * 4);
    text(fb, f, 56, 96, 120, tr("Update", "Обновление"), 0xffffff, 255);
    std::string line = std::string(tr("Installed: ", "Установлена: ")) + APP_VERSION;
    if (!v.latest.empty()) line += std::string(tr("     Latest release: ", "     Последний релиз: ")) + v.latest;
    text(fb, f, 30, 96, 180, line, 0xffffff, 190);
    rrect(fb, 96, 220, 1728, 720, 28, 0x000000, 140);

    const bool done = download == 2;
    std::vector<std::string> lines;
    std::string title, note;
    if (done) {
        title = tr("Downloaded. How to install", "Скачано. Как установить");
        lines = wrapText(f, 32,
            std::string(tr("1. Turn off \"Pin main menu\" in Orbita's settings, so the PS button opens the PS4 menu again.",
               "1. В настройках Орбиты выключите «Зафиксировать главное меню», чтобы кнопка PS снова открывала меню PS4.")) + "\n\n" +
            tr("2. Open PS4 settings, then GoldHEN, then Package Installer.",
               "2. Откройте настройки PS4, затем GoldHEN, затем Package Installer.") + "\n\n" +
            tr("3. Choose Orbita_update.pkg (version ", "3. Выберите Orbita_update.pkg (версия ") + saved + ").\n\n" +
            tr("4. If it will not install over the old version: press PS, delete Orbita and install the file again. Then turn the pin back on.",
               "4. Если поверх старой версии не ставится: нажмите PS, удалите Орбиту и установите файл ещё раз. Потом снова включите фиксацию.") + "\n\n" +
            tr("File: ", "Файл: ") + "/data/pkg/Orbita_update.pkg", 1640);
    } else {
        title = tr("What's new", "Что нового");
        if (v.checking && v.latest.empty()) note = tr("Checking...", "Проверяю...");
        else if (!v.failed.empty()) note = std::string(tr("update check failed ", "обновления не проверены ")) + v.failed;
        else if (v.notes.empty()) note = tr("The release has no description", "У релиза нет описания");
        lines = wrapText(f, 32, note.empty() ? v.notes : note, 1640);
    }
    text(fb, f, 38, 136, 286, title, 0xffffff, 255);
    const int shown = 12, count = lines.size();
    if (scroll > count - shown) scroll = count - shown;
    if (scroll < 0) scroll = 0;
    for (int i = 0; i < shown && scroll + i < count; i++) text(fb, f, 32, 136, 352 + i * 48, lines[scroll + i], 0xffffff, 225);
    if (count > shown) { // where we are in a long list
        const int high = 560 * shown / count;
        rrect(fb, 1796, 330 + (560 - high) * scroll / (count - shown), 6, high, 3, 0xffffff, 120);
    }

    std::string action, state;
    if (download == 1) {
        state = cancelling ? std::string(tr("Cancelling...", "Отмена..."))
                           : std::string(tr("Downloading: ", "Скачивание: ")) + std::to_string(percent) + "%";
        if (!cancelling) action = tr("Cancel download", "Отменить загрузку");
        rrect(fb, 96, 962, 1728, 8, 4, 0x808898, 130);
        if (percent) rrect(fb, 96, 962, 1728 * percent / 100, 8, 4, 0x2ecc71, 255);
    } else if (!done) {
        if (download == 3) {
            char code[16];
            snprintf(code, sizeof(code), "0x%X", (unsigned)error);
            state = std::string(tr("Download failed: ", "Не удалось скачать: ")) + code;
            if (v.newer) action = tr("Try again", "Повторить");
        } else if (v.newer && v.url.empty()) state = tr("No PKG is attached to this release yet", "К релизу пока не прикреплён PKG");
        else if (v.newer) action = tr("Download", "Скачать");
        else if (!v.checking && v.failed.empty()) state = tr("You have the latest version", "У вас последняя версия");
    }
    int x = 96;
    if (!action.empty()) x = icon(fb, f, download == 1 ? 3 : 2, x, 996), x = text(fb, f, 30, x, 1028, action, 0xffffff, 230) + 48;
    x = icon(fb, f, 6, x, 996);
    x = text(fb, f, 30, x, 1028, tr("Back", "Назад"), 0xffffff, 230) + 60;
    text(fb, f, 28, x, 1028, state, 0xffffff, 190);
}

// the pop-up over the home screen, as in Gyro Aim: a newer release was found
static void drawOffer(uint32_t *fb, FT_Face f, const UpdateView &v, int &scroll) {
    using namespace ui;
    rrect(fb, 0, 0, W, H, 0, 0x000000, 170);
    rrect(fb, 460, 200, 1000, 680, 32, 0x151b2b, 250);
    text(fb, f, 40, 516, 284, std::string(tr("Update available: version ", "Доступно обновление: версия ")) + v.latest, 0xffffff, 255);
    const std::vector<std::string> lines = wrapText(f, 28, v.notes, 870);
    const int shown = 9, count = lines.size();
    if (scroll > count - shown) scroll = count - shown;
    if (scroll < 0) scroll = 0;
    for (int i = 0; i < shown && scroll + i < count; i++) text(fb, f, 28, 516, 356 + i * 44, lines[scroll + i], 0xffffff, 200);
    if (count > shown) { // where we are in the list
        const int high = 390 * shown / count;
        rrect(fb, 1412, 334 + (390 - high) * scroll / (count - shown), 6, high, 3, 0xffffff, 120);
    }
    int x = icon(fb, f, 2, 516, 798);
    x = text(fb, f, 30, x, 830, tr("Download", "Скачать"), 0xffffff, 240) + 56;
    x = icon(fb, f, 6, x, 798);
    text(fb, f, 30, x, 830, tr("Later", "Позже"), 0xffffff, 240);
}
