// Waits for the PS button and brings the app to the front. Exits when FLAG is removed.
#include <time.h>
#include <sys/stat.h>
#include <orbis/Pad.h>
#include <orbis/SystemService.h>
#include "system.h"
#include "pads.h"
#include "playtime.h"
#include "psbutton.h"
#include "closewatch.h"

// what each launch answered, for FTP: /data/orbita/ps.log
static void note(const char *what, int result) {
    mkdir("/user/data/orbita", 0777);
    FILE *f = fopen("/user/data/orbita/ps.log", "a");
    if (!f) return;
    if (ftell(f) > 20000) f = freopen("/user/data/orbita/ps.log", "w", f);
    if (f) fprintf(f, "%lld %s 0x%08x\n", (long long)time(0), what, result), fclose(f);
}
// games and apps the system has open now; false when it cannot be told
static bool openTitles(std::set<std::string> &out) {
    lncReady();
    for (int app : {sceSystemServiceGetAppIdOfBigApp(), sceSystemServiceGetAppIdOfMiniApp()}) {
        if (app <= 0) continue;
        char title[32] = {0};
        if (sceLncUtilGetAppTitleId(app, title) != 0) return false;
        // NPXS: the system's own screens (settings, browser and so on)
        if (strcmp(title, APP_ID) && strcmp(title, DAEMON_ID) && strncmp(title, "NPXS", 4)) out.insert(title);
    }
    return true;
}
int main() {
    initLanguage();
    if (jailbreak()) {
        consoleLanguage();
        sceSystemServiceRegisterDaemon();
        sceUserServiceInitialize(0);
        scePadInit();
        ((int (*)(int))scePadSetProcessPrivilege)(1); // lets the daemon see the PS button
        Pads pads; // PS on any signed-in controller opens the app
        int user = 0, idle = 0;
        auto reopen = [&] { // handles go stale after rest mode or a new login
            pads.reset();
            sceUserServiceGetForegroundUser(&user);
            pads.refresh(user);
        };
        reopen();
        bool ready = false;
        for (int h : pads.handle) ready = ready || h >= 0;
        notify(ready ? tr("Main menu pin is active", "Фиксация главного меню включена")
                     : tr("Daemon: pad error", "Служба: ошибка геймпада"));
        bool again = false;
        PsButton button;
        CloseWatch watch;
        time_t pressed = 0;
        time_t last = time(0), beat = 0;
        PlayClock clock;
        int turn = 0;
        // 16 ms per turn; the flag is looked at twice a second
        while (++turn % 32 || access(FLAG, F_OK) == 0) {
            clock.tick();
            if (time(0) - last > 3) { // the clock jumped: the console was asleep
                sceKernelUsleep(2000000);
                reopen();
                again = false;
                button.forget();
                watch.forget();
            }
            last = time(0);
            pads.refresh(user);
            OrbisPadData d = pads.read();
            if (d.connected) {
                idle = 0;
                if (last - beat >= 2) {
                    FILE *f = fopen(BEAT, "w");
                    if (f) fprintf(f, "%lld\n", (long long)last), fclose(f);
                    beat = last;
                }
            } else if (++idle >= 125) { // about two seconds without any controller
                idle = 0;
                reopen();
            }
            bool now = d.buttons & 0x10000; // PS button
            // only a tap opens Orbita, on release; holding PS is left to the system.
            // One tap is one launch: repeated calls restart the PS4 switch screen and the picture blinks
            if (button.tap(d.connected, now, sceKernelGetProcessTime()) && last - pressed >= 2) {
                pressed = last;
                int r = launch(APP_ID);
                note("press", r);
                if (r < 0) { // refused: we were probably in front, so retry once after the home screen appears
                    again = true;
                    FILE *f = fopen(GO_HOME, "w"); // tells the app to go back to the first title
                    if (f) fclose(f);
                }
            }
            std::set<std::string> titles;
            if (turn % 32 == 0 && openTitles(titles)) { // twice a second
                const bool front = last - readNumber(PLAY_FRONT) <= 5;
                if (watch.closed(titles, front, sceKernelGetProcessTime())) {
                    int r = launch(APP_ID);
                    note("closed", r);
                    if (r < 0 && (unsigned)r != 0x8094000c) again = true; // one more try below
                }
            }
            if (again && !now) {
                sceKernelUsleep(700000);
                note("retry", launch(APP_ID));
                again = false;
            }
            sceKernelUsleep(16000);
        }
    } else notify(tr("Daemon: no access", "Служба: нет доступа"));
    sceSystemServiceLoadExec("exit", 0);
    return 0;
}
