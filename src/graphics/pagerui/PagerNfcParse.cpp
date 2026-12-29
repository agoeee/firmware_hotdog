#include "PagerNfcParse.h"
#include <stdio.h>
#include <string.h>

namespace pagerui
{
namespace
{
// NFC Forum URI record prefixes, by the record's first payload byte
const char *const URI_PREFIX[] = {
    "",
    "http://www.",
    "https://www.",
    "http://",
    "https://",
    "tel:",
    "mailto:",
    "ftp://anonymous:anonymous@",
    "ftp://ftp.",
    "ftps://",
    "sftp://",
    "smb://",
    "nfs://",
    "ftp://",
    "dav://",
    "news:",
    "telnet://",
    "imap:",
    "rtsp://",
    "urn:",
    "pop:",
    "sip:",
    "sips:",
    "tftp:",
    "btspp://",
    "btl2cap://",
    "btgoep://",
    "tcpobex://",
    "irdaobex://",
    "file://",
    "urn:epc:id:",
    "urn:epc:tag:",
    "urn:epc:pat:",
    "urn:epc:raw:",
    "urn:epc:",
    "urn:nfc:",
};

int b64(char c)
{
    if (c >= 'A' && c <= 'Z')
        return c - 'A';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 26;
    if (c >= '0' && c <= '9')
        return c - '0' + 52;
    if (c == '-' || c == '+')
        return 62;
    if (c == '_' || c == '/')
        return 63;
    return -1;
}
} // namespace

bool ndefFirstUri(const uint8_t *msg, size_t len, char *uri, size_t n)
{
    if (!msg || !uri || !n)
        return false;
    uri[0] = 0;
    size_t at = 0;
    while (at + 3 <= len) {
        const uint8_t head = msg[at++];
        const bool shortRecord = head & 0x10, hasId = head & 0x08, last = head & 0x40, chunked = head & 0x20;
        const uint8_t tnf = head & 0x07;
        const size_t typeLen = msg[at++];
        size_t payloadLen;
        if (shortRecord) {
            payloadLen = msg[at++];
        } else {
            if (at + 4 > len)
                return false;
            payloadLen = ((size_t)msg[at] << 24) | ((size_t)msg[at + 1] << 16) | ((size_t)msg[at + 2] << 8) | msg[at + 3];
            at += 4;
        }
        size_t idLen = 0;
        if (hasId) {
            if (at >= len)
                return false;
            idLen = msg[at++];
        }
        if (typeLen > len - at || idLen > len - at - typeLen || payloadLen > len - at - typeLen - idLen)
            return false; // runs past the end: not a message we can trust
        const uint8_t *type = msg + at;
        const uint8_t *payload = msg + at + typeLen + idLen;
        at += typeLen + idLen + payloadLen;
        if (chunked)
            continue;                                                           // chunked records are not used for links
        if (tnf == 0x01 && typeLen == 1 && type[0] == 'U' && payloadLen >= 1) { // well-known URI
            const uint8_t code = payload[0];
            const char *prefix = code < sizeof(URI_PREFIX) / sizeof(URI_PREFIX[0]) ? URI_PREFIX[code] : "";
            const size_t pl = strlen(prefix), rest = payloadLen - 1;
            if (pl + rest + 1 > n)
                return false;
            memcpy(uri, prefix, pl);
            memcpy(uri + pl, payload + 1, rest);
            uri[pl + rest] = 0;
            return true;
        }
        if (tnf == 0x03 && typeLen > 0) { // absolute URI: the link is the type field
            if (typeLen + 1 > n)
                return false;
            memcpy(uri, type, typeLen);
            uri[typeLen] = 0;
            return true;
        }
        if (last)
            break;
    }
    return false;
}

int channelUrlPayload(const char *uri, uint8_t *out, size_t cap)
{
    if (!uri || !out)
        return -1;
    const char *e = strstr(uri, "meshtastic.org/e/");
    if (!e)
        return -1;
    const char *hash = strchr(e, '#');
    if (!hash)
        return -1;
    size_t o = 0;
    uint32_t acc = 0;
    int bits = 0;
    for (const char *p = hash + 1; *p && *p != '=' && *p != '&' && *p != '?'; p++) {
        const int v = b64(*p);
        if (v < 0)
            return -1;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (o >= cap)
                return -1;
            out[o++] = (uint8_t)(acc >> bits);
        }
    }
    return o ? (int)o : -1;
}
} // namespace pagerui
