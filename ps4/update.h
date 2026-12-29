// Is there a newer release on GitHub? Asked in a thread; certificates are always verified.
#pragma once
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <atomic>
#include <string>
#include <orbis/Sysmodule.h>
#include <orbis/Net.h>
#include <orbis/Ssl.h>
#include <orbis/Http.h>
#include "cacerts.h"
#include "version.h" // written by build.sh: APP_VERSION, UPDATE_REPO
#include "release.h"
#include "sha256.h"
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>

// "2.15" or "v2.15" as one number; -1 for anything else
static int versionNumber(const std::string &s) {
    const char *p = s.c_str();
    if (*p == 'v' || *p == 'V') p++;
    int major = 0, minor = 0, end = 0;
    if (sscanf(p, "%2d.%2d%n", &major, &minor, &end) != 2 || p[end] || major < 0 || minor < 0) return -1;
    return major * 100 + minor;
}
// what happened on the last check, for reading over FTP
#define UPDATE_LOG "/data/orbita_update.log"
static void updateLog(bool fresh, const char *format, int a, int b, int c) {
    FILE *f = fopen(UPDATE_LOG, fresh ? "w" : "a");
    if (!f) return;
    fprintf(f, format, a, b, c);
    fclose(f);
}

struct UpdateCheck {
    std::atomic<int> state{0}; // 0 idle, 1 asking, 2 answered
    std::string latest;        // empty when the check failed
    std::string notes, url, sha; // release text, its package and the package's checksum
    int error = 0;             // HTTP status or system error code
    uint32_t verify = 0;       // why the certificate was refused (flags from the console)

    // the console keeps pointers to these, so they stay for as long as the app runs
    static int trust(int http) {
        const int count = sizeof(CA_LIST) / sizeof(CA_LIST[0]);
        static SslPem pem[count];
        static SslPem *list[count];
        for (int i = 0; i < count; i++) pem[i] = {CA_LIST[i], strlen(CA_LIST[i])}, list[i] = &pem[i];
        return sceHttpsLoadCert(http, count, list, 0, 0);
    }

    static int context() { // network, TLS and HTTP libraries, started once
        static int http = 0;
        if (http > 0) return http;
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET);
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL);
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP);
        sceNetInit();
        int net = sceNetPoolCreate("orbita", 64 * 1024, 0);
        if (net < 0) return net;
        int ssl = sceSslInit(512 * 1024);
        if (ssl < 0) return ssl;
        int ctx = sceHttpInit(net, ssl, 512 * 1024);
        if (ctx < 0) return ctx;
        int loaded = trust(ctx);
        updateLog(false, "certificates: %d, load result 0x%X, context %d\n", (int)(sizeof(CA_LIST) / sizeof(CA_LIST[0])), loaded, ctx);
        if (loaded < 0) return loaded;
        return http = ctx;
    }
    int ask(std::string &answer, int keepAlive) { // 0 on success
        int ctx = context();
        if (ctx < 0) return ctx;
        const char *url = "https://api.github.com/repos/" UPDATE_REPO "/releases/latest";
        verify = 0;
        int tpl = sceHttpCreateTemplate(ctx, "Orbita/" APP_VERSION, ORBIS_HTTP_VERSION_1_1, 1);
        if (tpl < 0) return tpl;
        sceHttpSetConnectTimeOut(tpl, 10000000);
        sceHttpSetSendTimeOut(tpl, 10000000);
        sceHttpSetResolveTimeOut(tpl, 10000000);
        ((int (*)(int, int))sceHttpSetAutoRedirect)(tpl, 1);
        ((int (*)(int, size_t))sceHttpSetResponseHeaderMaxSize)(tpl, 64 * 1024);
        int conn = sceHttpCreateConnectionWithURL(tpl, url, keepAlive), req = -1, result = conn;
        if (conn >= 0) result = req = sceHttpCreateRequestWithURL(conn, ORBIS_METHOD_GET, url, 0);
        if (req >= 0) {
            int32_t status = 0;
            result = sceHttpSendRequest(req, 0, 0);
            if (result < 0) { // the SDK declares this one without its parameters
                int sslError = 0;
                uint32_t flags = 0;
                if (((int (*)(int, int *, uint32_t *))sceHttpsGetSslError)(req, &sslError, &flags) >= 0) verify = flags;
                updateLog(false, "send 0x%X, ssl error 0x%X, flags 0x%X\n", result, sslError, (int)flags);
            }
            if (result >= 0) result = sceHttpGetStatusCode(req, &status);
            if (result >= 0 && status != 200) result = status;
            else if (result >= 0) {
                char chunk[4096];
                int n;
                while ((n = sceHttpReadData(req, chunk, sizeof(chunk))) > 0 && answer.size() < 512 * 1024) answer.append(chunk, n);
                result = n < 0 ? n : 0;
            }
            sceHttpDeleteRequest(req);
        }
        if (conn >= 0) sceHttpDeleteConnection(conn);
        sceHttpDeleteTemplate(tpl);
        return result;
    }
    static void *work(void *arg) {
        UpdateCheck *u = (UpdateCheck *)arg;
        std::string answer;
        updateLog(true, "Orbita update check%.0d%.0d%.0d\n", 0, 0, 0);
        u->error = u->ask(answer, 0); // as in Gyro Aim
        if (u->error < 0) { // the other way of connecting, certificates still verified
            answer.clear();
            u->error = u->ask(answer, 1);
        }
        updateLog(false, "result 0x%X, %d bytes, flags 0x%X\n", u->error, (int)answer.size(), (int)u->verify);
        std::string tag = u->error ? "" : jsonString(answer, "tag_name");
        u->latest = tag.size() > 16 ? "" : tag;
        u->notes = u->error ? "" : plainNotes(jsonString(answer, "body"));
        u->url = u->sha = "";
        if (!u->error) pkgAsset(answer, u->url, u->sha);
        u->state = 2;
        return 0;
    }
    void start() {
        if (!UPDATE_REPO[0] || state == 1) return;
        state = 1;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1 << 20);
        pthread_t t;
        if (pthread_create(&t, &attr, work, this)) state = 0;
        else pthread_detach(t);
        pthread_attr_destroy(&attr);
    }
    bool newer() const { return versionNumber(latest) > versionNumber(APP_VERSION); }
};

// Downloading the release's package to where GoldHEN's Package Installer looks for it.
// GitHub's download host has a certificate the console refuses, so that one is not checked;
// the file is compared with the SHA-256 received over the verified connection instead.
#define UPDATE_PKG "/data/pkg/Orbita_update.pkg"

static int acceptCert(int, unsigned int, void *const[], int, void *) { return 0; }

struct UpdateDownload {
    std::atomic<int> state{0};   // 0 idle, 1 downloading, 2 saved, 3 failed
    std::atomic<int> percent{0};
    std::atomic<bool> cancel{false}; // set by the screen; the thread stops and removes the part file
    int error = 0; // HTTP status, system error, or: -2 cannot write, -4 no checksum, -5 damaged file
    std::string url, sha, version;

    // value of the Location header; the header block is not NUL-terminated
    static std::string location(const char *h, size_t n) {
        static const char key[] = "location:";
        for (size_t i = 0; i + 9 < n; i++) {
            if (i && h[i - 1] != '\n') continue;
            size_t k = 0;
            while (k < 9 && (h[i + k] | 0x20) == key[k]) k++;
            if (k < 9) continue;
            size_t j = i + 9, end;
            while (j < n && h[j] == ' ') j++;
            for (end = j; end < n && h[end] != '\r' && h[end] != '\n'; end++) {}
            return std::string(h + j, end - j);
        }
        return "";
    }
    // one attempt: follows redirects and continues the .part file from where it ended
    bool fetch(int tpl) {
        std::string at = url;
        // lseek: the SDK's struct stat does not match the PS4 kernel
        const int part = open(UPDATE_PKG ".part", O_RDONLY);
        const off_t end = part < 0 ? 0 : lseek(part, 0, SEEK_END);
        if (part >= 0) close(part);
        size_t have = end > 0 ? (size_t)end : 0;
        for (int hop = 0; hop < 6 && !cancel; hop++) {
            int conn = sceHttpCreateConnectionWithURL(tpl, at.c_str(), 0);
            if (conn < 0) { error = conn; return false; }
            int req = sceHttpCreateRequestWithURL(conn, ORBIS_METHOD_GET, at.c_str(), 0);
            if (req < 0) { error = req; sceHttpDeleteConnection(conn); return false; }
            if (have) {
                char range[48];
                snprintf(range, sizeof(range), "bytes=%zu-", have);
                ((int (*)(int, const char *, const char *, int))sceHttpAddRequestHeader)(req, "Range", range, 0);
            }
            int32_t status = 0;
            bool ok = false;
            std::string next;
            int r = sceHttpSendRequest(req, 0, 0);
            if (r >= 0) r = sceHttpGetStatusCode(req, &status);
            if (r < 0) error = r;
            else if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
                char *h = 0;
                size_t n = 0;
                if (((int (*)(int, char **, size_t *))sceHttpGetAllResponseHeaders)(req, &h, &n) >= 0 && h) next = location(h, n);
                if (next.compare(0, 8, "https://")) next = "", error = status;
            } else if (status == 200 || status == 206) {
                if (status == 200) have = 0; // the range was ignored: start over
                int kind = 0;
                size_t length = 0;
                if (((int (*)(int, int *, size_t *))sceHttpGetResponseContentLength)(req, &kind, &length) < 0 || kind) length = 0;
                const size_t total = length ? have + length : 0;
                FILE *f = fopen(UPDATE_PKG ".part", have ? "ab" : "wb");
                if (!f) error = -2;
                else {
                    static char chunk[64 * 1024];
                    int n;
                    while ((n = sceHttpReadData(req, chunk, sizeof(chunk))) > 0) {
                        if (cancel) { n = -3; break; }
                        if (fwrite(chunk, 1, n, f) != (size_t)n) { n = -2; break; }
                        have += n;
                        if (total) percent = (int)(have * 100 / total);
                    }
                    ok = !fclose(f) && n == 0 && (!total || have == total);
                    if (!ok) error = n < 0 ? n : -1;
                }
            } else {
                error = status;
                if (status == 416) unlink(UPDATE_PKG ".part");
            }
            sceHttpDeleteRequest(req);
            sceHttpDeleteConnection(conn);
            if (next.empty()) return ok;
            at = next;
        }
        return false;
    }
    bool run() {
        int ctx = UpdateCheck::context();
        if (ctx < 0) { error = ctx; return false; }
        if (sha.size() != 64) { error = -4; return false; }
        int tpl = sceHttpCreateTemplate(ctx, "Orbita/" APP_VERSION, ORBIS_HTTP_VERSION_1_1, 1);
        if (tpl < 0) { error = tpl; return false; }
        sceHttpSetConnectTimeOut(tpl, 10000000); // so that a cancel is not left waiting
        ((int (*)(int, int))sceHttpSetAutoRedirect)(tpl, 0); // fetch() follows them
        // GitHub's redirect sends more headers than the default limit allows
        ((int (*)(int, size_t))sceHttpSetResponseHeaderMaxSize)(tpl, 64 * 1024);
        ((int (*)(int, uint32_t))sceHttpsDisableOption)(tpl, 0x01 | 0x04 | 0x08 | 0x10 | 0x20);
        ((int (*)(int, void *, void *))sceHttpsSetSslCallback)(tpl, (void *)acceptCert, 0);
        mkdir("/data/pkg", 0777);
        unlink(UPDATE_PKG ".part");
        bool ok = false;
        for (int attempt = 0; attempt < 4 && !ok && !cancel; attempt++) {
            if (attempt) usleep(1500000);
            ok = fetch(tpl);
        }
        sceHttpDeleteTemplate(tpl);
        if (!ok || cancel) return false;
        unsigned char head[0x50] = {0};
        FILE *f = fopen(UPDATE_PKG ".part", "rb");
        const size_t got = f ? fread(head, 1, sizeof(head), f) : 0;
        if (f) fclose(f);
        char hex[65] = "";
        // a package, of this very app, exactly as GitHub has it
        if (got != sizeof(head) || memcmp(head, "\x7f" "CNT", 4) || memcmp(head + 0x47, "IFPS00001", 9) ||
            !sha256_file(UPDATE_PKG ".part", hex) || sha != hex) {
            error = -5;
            return false;
        }
        if (cancel) return false;
        unlink(UPDATE_PKG);
        if (rename(UPDATE_PKG ".part", UPDATE_PKG)) { error = -2; return false; }
        return true;
    }
    static void *work(void *arg) {
        UpdateDownload *d = (UpdateDownload *)arg;
        const bool ok = d->run();
        if (!ok) unlink(UPDATE_PKG ".part");
        d->state = ok ? 2 : d->cancel ? 0 : 3;
        return 0;
    }
    void start(const std::string &from, const std::string &checksum, const std::string &ver) {
        if (state == 1) return;
        url = from, sha = checksum, version = ver, error = 0, percent = 0, cancel = false, state = 1;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1 << 20);
        pthread_t t;
        if (pthread_create(&t, &attr, work, this)) error = -1, state = 3;
        else pthread_detach(t);
        pthread_attr_destroy(&attr);
    }
};
