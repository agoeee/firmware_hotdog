// The download runs in its own FreeRTOS task on core 0 (the mesh, the radio and the UI share core 1), using
// ESP-IDF's HTTP client and HTTPS OTA with the built-in certificate bundle, so GitHub's certificate is checked.
#include "configuration.h"

#if defined(PAGER_UI)
#include "PagerOta.h"
#include "PagerOtaDate.h"
#include <stdio.h>
#include <string.h>

#if HAS_WIFI
#include "mesh/wifi/WiFiAPClient.h"
#include <WiFi.h>
#include <esp_attr.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <esp_https_ota.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_task_wdt.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <memory>
#include <new>

// Built without these, every HTTPS request fails before it starts (see the meshdog env's custom_sdkconfig)
#if !CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS
#error "MeshDog needs CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS=y"
#endif
#if !defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_MAX_CERTS) || CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_MAX_CERTS < 50
#error "MeshDog needs the CA bundle with room for its certificates (CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_MAX_CERTS)"
#endif

#ifndef MESHDOG_UPDATE_REPO
#define MESHDOG_UPDATE_REPO "agoeee/firmware_hotdog"
#endif
#ifndef MESHDOG_COMMIT_TIME // set by the meshdog env from git
#define MESHDOG_COMMIT_TIME 0
#endif

namespace
{
enum class State : uint8_t { Idle, Checking, Downloading, Done, Installed };
volatile State state = State::Idle;
volatile int percent = 0;
char result[72] = "";
char assetUrl[256] = "";
char newVersion[48] = "";
char newDate[24] = ""; // when the release's commit was made
bool onlyCheck = false;
char lastResult[72] = "";

// What the task is doing, kept through a restart (RTC memory survives a crash, not a power cut): if the
// pager restarts mid-check, the Status row says where it stopped instead of nothing at all.
constexpr uint32_t STEP_MAGIC = 0x4D444F54; // "MDOT"
RTC_NOINIT_ATTR uint32_t stepMagic;
RTC_NOINIT_ATTR char stepName[40];
void step(const char *what)
{
    snprintf(stepName, sizeof(stepName), "%s", what ? what : "");
    stepMagic = what ? STEP_MAGIC : 0;
    if (what)
        LOG_INFO("MeshDog update: %s (free internal %u, PSRAM %u)", what, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
}

// An error's name without the ESP_ERR_ prefix, so it fits the Status row ("HTTP_CONNECT")
const char *errName(esp_err_t err)
{
    const char *n = esp_err_to_name(err);
    if (!strncmp(n, "ESP_ERR_", 8))
        return n + 8;
    if (!strncmp(n, "ESP_", 4))
        return n + 4;
    return n;
}

// The release list answer, collected as it streams in (PSRAM: it can be tens of KB)
struct Body {
    char *buf;
    size_t len, cap;
};

esp_err_t collect(esp_http_client_event_t *e)
{
    if (e->event_id == HTTP_EVENT_ON_DATA && e->user_data) {
        Body *b = (Body *)e->user_data;
        const size_t room = b->cap - 1 - b->len;
        const size_t n = (size_t)e->data_len < room ? (size_t)e->data_len : room;
        memcpy(b->buf + b->len, e->data, n);
        b->len += n;
        b->buf[b->len] = 0;
    }
    return ESP_OK;
}

// The update file of the newest release: the .bin asset without "factory" in its name
bool findRelease()
{
    Body body{(char *)heap_caps_malloc(64 * 1024, MALLOC_CAP_SPIRAM), 0, 64 * 1024};
    if (!body.buf) {
        snprintf(result, sizeof(result), "no memory for the check");
        return false;
    }
    body.buf[0] = 0;
    esp_http_client_config_t cfg = {};
    cfg.url = "https://api.github.com/repos/" MESHDOG_UPDATE_REPO "/releases/latest";
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.event_handler = collect;
    cfg.user_data = &body;
    cfg.timeout_ms = 15000;
    // Headers must fit the receive buffer whole, or the request fails: GitHub's run to several KB,
    // with single lines (its content security policy) over 4 KB on the download redirect
    cfg.buffer_size = 8192;
    step("connecting to GitHub");
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (!c) {
        heap_caps_free(body.buf);
        snprintf(result, sizeof(result), "could not start a connection");
        return false;
    }
    esp_http_client_set_header(c, "User-Agent", "MeshDog");
    esp_http_client_set_header(c, "Accept", "application/vnd.github+json");
    const esp_err_t err = esp_http_client_perform(c);
    const int code = esp_http_client_get_status_code(c);
    esp_http_client_cleanup(c);
    step("reading the release");
    bool ok = false;
    if (err != ESP_OK || code != 200) {
        if (err != ESP_OK)
            snprintf(result, sizeof(result), "No GitHub: %s", errName(err));
        else
            snprintf(result, sizeof(result), "GitHub answered %d", code);
        LOG_WARN("MeshDog update check: %s", result);
    } else {
        // "tag_name": "meshdog-2.8.4.abc1234-abc1234"
        const char *t = strstr(body.buf, "\"tag_name\"");
        if (t && (t = strchr(t + 10, '"'))) {
            const char *e = strchr(t + 1, '"');
            if (e) {
                snprintf(newVersion, sizeof(newVersion), "%.*s", (int)(e - t - 1), t + 1);
            }
        }
        // "created_at": "2026-12-22T18:04:05Z", the release's own, which comes before its files'
        newDate[0] = 0;
        const char *d = strstr(body.buf, "\"created_at\"");
        const char *files = strstr(body.buf, "\"assets\"");
        if (d && (!files || d < files) && (d = strchr(d + 12, '"')))
            snprintf(newDate, sizeof(newDate), "%.20s", d + 1);
        // Each "browser_download_url": "https://.../firmware-tlora-pager-meshdog-....bin"
        for (const char *p = body.buf; (p = strstr(p, "\"browser_download_url\"")) != nullptr; p++) {
            const char *s = strchr(p + 22, '"');
            const char *e = s ? strchr(s + 1, '"') : nullptr;
            if (!e)
                break;
            const int len = (int)(e - s - 1);
            const char *u = s + 1;
            const bool bin = len > 4 && !strncmp(u + len - 4, ".bin", 4);
            const bool factory = memmem(u, len, "factory", 7) != nullptr;
            if (bin && !factory && len < (int)sizeof(assetUrl)) {
                snprintf(assetUrl, sizeof(assetUrl), "%.*s", len, u);
                ok = true;
                break;
            }
        }
        if (!ok)
            snprintf(result, sizeof(result), "no update file in the newest release");
    }
    heap_caps_free(body.buf);
    return ok;
}

void run(void *)
{
    state = State::Checking;
    if (!findRelease()) {
        state = State::Done;
        vTaskDelete(nullptr);
        return;
    }
    // The running version (e.g. 2.8.4.31d3496) is part of the release tag
    if (strstr(newVersion, optstr(APP_VERSION))) {
        snprintf(result, sizeof(result), "Device is up to date");
        state = State::Done;
        vTaskDelete(nullptr);
        return;
    }
    // A test build made after the newest release: "updating" would put the older one back
    if (!pagerui::releaseIsNewer(newDate, MESHDOG_COMMIT_TIME)) {
        snprintf(result, sizeof(result), "Newer than the latest release");
        state = State::Done;
        vTaskDelete(nullptr);
        return;
    }
    if (onlyCheck) {
        // The tag is meshdog-<version>-<commit>: show just the version
        const char *v = strncmp(newVersion, "meshdog-", 8) ? newVersion : newVersion + 8;
        const char *dash = strrchr(v, '-');
        const int len = dash ? (int)(dash - v) : (int)strlen(v);
        snprintf(result, sizeof(result), "Update available: %.*s", len < 40 ? len : 40, v);
        state = State::Done;
        vTaskDelete(nullptr);
        return;
    }
    state = State::Downloading;
    percent = 0;
    step("downloading the update");
    esp_http_client_config_t http = {};
    http.url = assetUrl;
    http.crt_bundle_attach = esp_crt_bundle_attach;
    http.timeout_ms = 20000;
    http.buffer_size = 8192; // the redirect to the file carries a header line over 4 KB
    http.buffer_size_tx = 2048;
    http.keep_alive_enable = true;
    esp_https_ota_config_t ota = {};
    ota.http_config = &http;
    esp_https_ota_handle_t h = nullptr;
    esp_err_t err = esp_https_ota_begin(&ota, &h);
    if (err == ESP_OK) {
        const int total = esp_https_ota_get_image_size(h);
        while ((err = esp_https_ota_perform(h)) == ESP_ERR_HTTPS_OTA_IN_PROGRESS) {
            if (total > 0)
                percent = (int)((int64_t)esp_https_ota_get_image_len_read(h) * 100 / total);
        }
        if (err == ESP_OK && esp_https_ota_is_complete_data_received(h))
            err = esp_https_ota_finish(h); // checks the image and makes it the one to boot
        else
            esp_https_ota_abort(h);
    }
    if (err == ESP_OK) {
        snprintf(result, sizeof(result), "installed %s - restarting", newVersion);
        state = State::Installed;
    } else {
        snprintf(result, sizeof(result), "Failed: %s", errName(err));
        LOG_WARN("MeshDog update: %s", result);
        state = State::Done;
    }
    vTaskDelete(nullptr);
}
} // namespace

bool pagerOtaStart(char *note, size_t n, bool checkOnly)
{
    if (state == State::Checking || state == State::Downloading) {
        snprintf(note, n, "already updating");
        return false;
    }
    if (!isWifiAvailable() || !WiFi.isConnected()) {
        snprintf(note, n, "connect to WiFi first (Settings > Network)");
        return false;
    }
    state = State::Checking;
    result[0] = 0;
    onlyCheck = checkOnly;
    // Core 0: WiFi's own core, away from the mesh on core 1. TLS wants a roomy stack.
    if (xTaskCreatePinnedToCore(run, "meshdogOta", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
        state = State::Idle;
        snprintf(note, n, "could not start the update");
        return false;
    }
    snprintf(note, n, "checking for an update...");
    return true;
}

bool pagerOtaStatus(char *note, size_t n, bool &done, bool &restart, int &pct)
{
    done = restart = false;
    pct = -1;
    switch (state) {
    case State::Idle:
        return false;
    case State::Checking:
        snprintf(note, n, "Checking for an update");
        return true;
    case State::Downloading:
        snprintf(note, n, "Downloading update");
        pct = percent;
        return true;
    case State::Installed:
        restart = true;
        // fall through
    case State::Done:
        done = true;
        snprintf(note, n, "%s", result);
        snprintf(lastResult, sizeof(lastResult), "%s", result);
        step(nullptr);
        state = State::Idle;
        return true;
    }
    return false;
}

void pagerOtaDescribe(char *buf, size_t n)
{
    static bool bootChecked = false;
    if (!bootChecked) { // a check or update cut short by a restart
        bootChecked = true;
        if (stepMagic == STEP_MAGIC && state == State::Idle) {
            stepName[sizeof(stepName) - 1] = 0;
            snprintf(lastResult, sizeof(lastResult), "restarted while %s", stepName);
            stepMagic = 0;
        }
    }
    if (state == State::Checking)
        snprintf(buf, n, "checking...");
    else if (state == State::Downloading)
        snprintf(buf, n, "downloading %d%%", (int)percent);
    else if (state == State::Done || state == State::Installed)
        snprintf(buf, n, "%s", result);
    else if (lastResult[0])
        snprintf(buf, n, "%s", lastResult);
    else
        snprintf(buf, n, "running %s", optstr(APP_VERSION));
}

void pagerOtaFinishAtBoot(void (*status)(const char *))
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (!running || running->subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1)
        return;
    const esp_partition_t *first = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
    if (!first)
        return;
    // How long the image in this slot is
    esp_image_metadata_t meta = {};
    const esp_partition_pos_t pos = {running->address, running->size};
    if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &pos, &meta) != ESP_OK || !meta.image_len || meta.image_len > first->size)
        return;
    if (status)
        status("finishing the update...");
    // A 64 KB block at a time: erase, then copy, minding the watchdog between blocks
    constexpr size_t CHUNK = 4096;
    std::unique_ptr<uint8_t[]> chunk(new (std::nothrow) uint8_t[CHUNK]); // only here: not worth 4 KB of RAM for good
    if (!chunk)
        return;
    const size_t block = 64 * 1024;
    for (size_t at = 0; at < meta.image_len; at += block) {
        const size_t end = at + block < meta.image_len ? at + block : meta.image_len;
        const size_t eraseLen = ((end - at) + 4095) & ~(size_t)4095;
        if (esp_partition_erase_range(first, at, eraseLen) != ESP_OK)
            return; // the second slot still boots; the copy is tried again next start
        for (size_t off = at; off < end; off += CHUNK) {
            const size_t n = end - off < CHUNK ? end - off : CHUNK;
            if (esp_partition_read(running, off, chunk.get(), n) != ESP_OK ||
                esp_partition_write(first, off, chunk.get(), n) != ESP_OK)
                return;
        }
        esp_task_wdt_reset();
    }
    // Only a copy that checks out becomes the one to boot
    esp_image_metadata_t check = {};
    const esp_partition_pos_t firstPos = {first->address, first->size};
    if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &firstPos, &check) != ESP_OK || check.image_len != meta.image_len)
        return;
    if (esp_ota_set_boot_partition(first) == ESP_OK) {
        if (status)
            status("update done - restarting...");
        delay(300);
        esp_restart();
    }
}

#else
bool pagerOtaStart(char *note, size_t n, bool)
{
    snprintf(note, n, "no WiFi in this build");
    return false;
}
bool pagerOtaStatus(char *, size_t, bool &done, bool &restart, int &pct)
{
    done = restart = false;
    pct = -1;
    return false;
}
void pagerOtaFinishAtBoot(void (*)(const char *)) {}
void pagerOtaDescribe(char *buf, size_t n)
{
    snprintf(buf, n, "no WiFi in this build");
}
#endif
#endif
