// Map tiles over WiFi: a FreeRTOS task on core 0 (WiFi's core; the mesh and the UI share core 1) fetches
// each tile over HTTPS into PSRAM and writes it to /tiles/{z}/{x}/{y}.png or .jpg, where the map reads.
//
// The tiles come from the USGS National Map topo layer (US government, public domain), unless the first
// line of /meshdog/tiles.txt on the card holds another address with {z}, {x} and {y} in it. Many tile
// servers, OpenStreetMap's own among them, do not allow downloading for offline use: check yours does.
#include "configuration.h"

#if defined(PAGER_UI)
#include "PagerTileFetch.h"
#include <stdio.h>
#include <string.h>

#if HAS_WIFI && defined(HAS_SDCARD)
#include "PagerSd.h"
#include "SPILock.h"
#include "mesh/wifi/WiFiAPClient.h"
#include <SD.h>
#include <WiFi.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <math.h>

// Built without these, every HTTPS request fails before it starts (see the meshdog env's custom_sdkconfig)
#if !CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS
#error "MeshDog needs CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS=y"
#endif
#if !defined(CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_MAX_CERTS) || CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_MAX_CERTS < 50
#error "MeshDog needs the CA bundle with room for its certificates (CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_MAX_CERTS)"
#endif

namespace
{
const char *const DEFAULT_URL = "https://basemap.nationalmap.gov/arcgis/rest/services/USGSTopo/MapServer/tile/{z}/{y}/{x}";
constexpr int DEFAULT_MAX_Z = 16;      // the USGS layer's most detailed
constexpr int MAX_TILES = 2000;        // about 30-60 MB of card, some minutes over WiFi
constexpr size_t TILE_CAP = 96 * 1024; // what the map reads; bigger tiles are skipped

enum class State : uint8_t { Idle, Running, Done };
volatile State state = State::Idle;
volatile bool stopAsked = false;
volatile int done = 0, total = 0, fetched = 0, failed = 0;
char result[72];
char url[200];
int maxZ = DEFAULT_MAX_Z;

struct Area {
    int z0, z1;
    double lat, lon;     // centre
    double halfW, halfH; // half the area in pixels at zoom zc
    int zc;
} area;

void tileRange(int z, long &x0, long &x1, long &y0, long &y1)
{
    const double world = 256.0 * (double)(1L << z);
    const double s = sin(area.lat * M_PI / 180);
    const double px = (area.lon + 180) / 360 * world;
    const double py = (0.5 - log((1 + s) / (1 - s)) / (4 * M_PI)) * world;
    const double f = pow(2.0, z - area.zc);
    const long last = (1L << z) - 1;
    x0 = (long)floor((px - area.halfW * f) / 256), x1 = (long)floor((px + area.halfW * f) / 256);
    y0 = (long)floor((py - area.halfH * f) / 256), y1 = (long)floor((py + area.halfH * f) / 256);
    x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > last ? last : x1, y1 = y1 > last ? last : y1;
}

int countTiles()
{
    int n = 0;
    for (int z = area.z0; z <= area.z1; z++) {
        long x0, x1, y0, y1;
        tileRange(z, x0, x1, y0, y1);
        n += (int)((x1 - x0 + 1) * (y1 - y0 + 1));
    }
    return n;
}

// The address of one tile: {z}, {x} and {y} filled in
void tileUrl(char *out, size_t n, int z, long x, long y)
{
    size_t o = 0;
    for (const char *p = url; *p && o + 12 < n; p++) {
        if (p[0] == '{' && p[2] == '}' && (p[1] == 'z' || p[1] == 'x' || p[1] == 'y')) {
            o += snprintf(out + o, n - o, "%ld", p[1] == 'z' ? (long)z : p[1] == 'x' ? x : y);
            p += 2;
        } else {
            out[o++] = *p;
        }
    }
    out[o] = 0;
}

bool haveTile(int z, long x, long y)
{
    char path[48];
    concurrency::LockGuard g(spiLock);
    snprintf(path, sizeof(path), "/tiles/%d/%ld/%ld.png", z, x, y);
    if (SD.exists(path))
        return true;
    snprintf(path, sizeof(path), "/tiles/%d/%ld/%ld.jpg", z, x, y);
    return SD.exists(path);
}

struct Body {
    uint8_t *buf;
    size_t len;
    bool tooBig;
};

esp_err_t collect(esp_http_client_event_t *e)
{
    Body *b = (Body *)e->user_data;
    if (e->event_id == HTTP_EVENT_ON_DATA && b) {
        if (b->len + e->data_len > TILE_CAP) {
            b->tooBig = true;
        } else {
            memcpy(b->buf + b->len, e->data, e->data_len);
            b->len += e->data_len;
        }
    }
    return ESP_OK;
}

// Folders are made once per column, and the file goes out 4 KB at a time: the radio shares this bus
bool saveTile(int z, long x, long y, const Body &b)
{
    const bool png = b.len > 4 && b.buf[0] == 0x89 && b.buf[1] == 'P';
    const bool jpg = b.len > 3 && b.buf[0] == 0xFF && b.buf[1] == 0xD8;
    if (!png && !jpg)
        return false; // an error page, not a picture
    static long madeZ = -1, madeX = -1;
    char path[48];
    File f;
    {
        concurrency::LockGuard g(spiLock);
        if (z != madeZ || x != madeX) {
            SD.mkdir("/tiles");
            snprintf(path, sizeof(path), "/tiles/%d", z);
            SD.mkdir(path);
            snprintf(path, sizeof(path), "/tiles/%d/%ld", z, x);
            madeZ = SD.mkdir(path) || SD.exists(path) ? z : -1, madeX = x;
        }
        snprintf(path, sizeof(path), "/tiles/%d/%ld/%ld.%s", z, x, y, png ? "png" : "jpg");
        f = SD.open(path, FILE_WRITE);
    }
    size_t done = 0;
    while (f && done < b.len) {
        concurrency::LockGuard g(spiLock);
        const size_t w = f.write(b.buf + done, b.len - done < 4096 ? b.len - done : 4096);
        if (!w)
            break;
        done += w;
    }
    const bool ok = f && done == b.len;
    concurrency::LockGuard g(spiLock);
    if (f)
        f.close();
    if (!ok)
        SD.remove(path);
    return ok;
}

void run(void *)
{
    Body body{(uint8_t *)heap_caps_malloc(TILE_CAP, MALLOC_CAP_SPIRAM), 0, false};
    esp_http_client_config_t cfg = {};
    cfg.url = DEFAULT_URL; // replaced per tile
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.event_handler = collect;
    cfg.user_data = &body;
    cfg.timeout_ms = 15000;
    cfg.buffer_size = 8192; // a whole header must fit, and some servers send long ones
    cfg.keep_alive_enable = true;
    esp_http_client_handle_t c = body.buf ? esp_http_client_init(&cfg) : nullptr;
    if (c)
        esp_http_client_set_header(c, "User-Agent", "MeshDog/1.0 (Meshtastic T-LoRa Pager offline map)");
    int streak = 0; // failures in a row: the server or WiFi is gone
    char addr[256];
    for (int z = area.z0; c && z <= area.z1 && !stopAsked; z++) {
        long x0, x1, y0, y1;
        tileRange(z, x0, x1, y0, y1);
        for (long x = x0; x <= x1 && !stopAsked; x++) {
            for (long y = y0; y <= y1 && !stopAsked; y++) {
                if (!haveTile(z, x, y)) {
                    tileUrl(addr, sizeof(addr), z, x, y);
                    body.len = 0;
                    body.tooBig = false;
                    esp_http_client_set_url(c, addr);
                    const esp_err_t err = esp_http_client_perform(c);
                    const int code = esp_http_client_get_status_code(c);
                    if (err == ESP_OK && code == 200 && !body.tooBig && saveTile(z, x, y, body)) {
                        fetched++;
                        streak = 0;
                    } else {
                        failed++;
                        if (code == 404 || body.tooBig) // no tile there (sea, edge of the layer): not a failure
                            streak = 0;
                        else if (++streak >= 8)
                            stopAsked = true;
                    }
                    vTaskDelay(pdMS_TO_TICKS(30)); // gentle on the server, and on WiFi beside Bluetooth
                }
                done++;
            }
        }
    }
    if (c)
        esp_http_client_cleanup(c);
    if (body.buf)
        heap_caps_free(body.buf);
    if (!body.buf)
        snprintf(result, sizeof(result), "no memory for map tiles");
    else if (streak >= 8)
        snprintf(result, sizeof(result), "tiles stopped: no answer from server or card (%d saved)", (int)fetched);
    else if (stopAsked)
        snprintf(result, sizeof(result), "tiles stopped - %d saved", (int)fetched);
    else
        snprintf(result, sizeof(result), "map tiles done - %d new, %d already there", (int)fetched,
                 (int)(total - fetched - failed));
    state = State::Done;
    vTaskDelete(nullptr);
}

// The tile address: the first line of /meshdog/tiles.txt, or the USGS topo layer
void loadUrl()
{
    snprintf(url, sizeof(url), "%s", DEFAULT_URL);
    maxZ = DEFAULT_MAX_Z;
    concurrency::LockGuard g(spiLock);
    File f = SD.open("/meshdog/tiles.txt", FILE_READ);
    if (!f)
        return;
    char line[sizeof(url)];
    const size_t n = f.readBytesUntil('\n', line, sizeof(line) - 1);
    f.close();
    line[n] = 0;
    size_t len = n;
    while (len && (line[len - 1] == '\r' || line[len - 1] == ' '))
        line[--len] = 0;
    if (!strncmp(line, "https://", 8) && strstr(line, "{z}") && strstr(line, "{x}") && strstr(line, "{y}")) {
        snprintf(url, sizeof(url), "%s", line);
        maxZ = 18;
    }
}
} // namespace

bool pagerTilesStart(int z, double lat, double lon, char *note, size_t n)
{
    if (state == State::Running) {
        stopAsked = true;
        snprintf(note, n, "stopping the tile download...");
        return false;
    }
    if (!isWifiAvailable() || !WiFi.isConnected()) {
        snprintf(note, n, "connect to WiFi first to get map tiles");
        return false;
    }
    if (!pagerSdCardReady()) {
        snprintf(note, n, "put in an SD card for map tiles");
        return false;
    }
    loadUrl();
    area.zc = z;
    area.lat = lat > 85 ? 85 : lat < -85 ? -85 : lat;
    area.lon = lon;
    area.halfW = 480; // twice the screen, each way
    area.halfH = 204;
    area.z0 = z - 4 < 6 ? (z < 6 ? z : 6) : z - 4;
    area.z1 = z + 3 > maxZ ? maxZ : z + 3;
    if (area.z1 < area.z0)
        area.z1 = area.z0;
    while (area.z1 > area.z0 && countTiles() > MAX_TILES)
        area.z1--;
    total = countTiles();
    done = fetched = failed = 0;
    stopAsked = false;
    state = State::Running;
    if (xTaskCreatePinnedToCore(run, "meshdogTiles", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
        state = State::Idle;
        snprintf(note, n, "could not start the tile download");
        return false;
    }
    snprintf(note, n, "getting %d tiles, zoom %d-%d", (int)total, area.z0, area.z1);
    return true;
}

bool pagerTilesStatus(char *note, size_t n, bool &finished, int &percent, char *detail, size_t dn)
{
    finished = false;
    percent = -1;
    if (state == State::Idle)
        return false;
    if (state == State::Running) {
        snprintf(note, n, stopAsked ? "Stopping map tiles" : "Downloading map tiles");
        snprintf(detail, dn, "%d of %d", (int)done, (int)total);
        percent = total ? (int)done * 100 / total : 0;
        return true;
    }
    finished = true;
    snprintf(note, n, "%s", result);
    state = State::Idle;
    return true;
}

#else
bool pagerTilesStart(int, double, double, char *note, size_t n)
{
    snprintf(note, n, "no WiFi or SD card in this build");
    return false;
}
bool pagerTilesStatus(char *, size_t, bool &finished, int &percent, char *, size_t)
{
    finished = false;
    percent = -1;
    return false;
}
#endif
#endif
