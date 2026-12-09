// Reading a channel link off an NFC tag: NDEF URI records (short, long, with an ID, absolute URI, several
// records), damaged or oversized messages, and decoding Meshtastic channel links.
#include "PagerNfcParse.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
using namespace pagerui;

// A short well-known URI record, as phones and tag writers make them
static std::vector<uint8_t> uriRecord(uint8_t head, uint8_t prefix, const char *rest, const char *id = nullptr)
{
    std::vector<uint8_t> r;
    const size_t len = strlen(rest) + 1;
    const bool sr = len < 256;
    r.push_back((uint8_t)(head | (sr ? 0x10 : 0) | (id ? 0x08 : 0) | 0x01));
    r.push_back(1); // type length
    if (sr) {
        r.push_back((uint8_t)len);
    } else {
        r.push_back(0), r.push_back(0), r.push_back((uint8_t)(len >> 8)), r.push_back((uint8_t)len);
    }
    if (id)
        r.push_back((uint8_t)strlen(id));
    r.push_back('U');
    if (id)
        r.insert(r.end(), id, id + strlen(id));
    r.push_back(prefix);
    r.insert(r.end(), rest, rest + strlen(rest));
    return r;
}

int main()
{
    char uri[600];
    uint8_t out[512];

    // The default LongFast channel link, written with the "https://" prefix byte
    auto m = uriRecord(0xC0, 0x04, "meshtastic.org/e/#CgMSAQESBggBOAFAAw");
    assert(ndefFirstUri(m.data(), m.size(), uri, sizeof(uri)));
    assert(!strcmp(uri, "https://meshtastic.org/e/#CgMSAQESBggBOAFAAw"));
    int n = channelUrlPayload(uri, out, sizeof(out));
    assert(n == 13 && out[0] == 0x0A && out[1] == 0x03); // ChannelSet.settings, 3 bytes: psk = default key
    assert(out[2] == 0x12 && out[3] == 0x01 && out[4] == 0x01);

    // "Add" links carry ?add=true before the '#'
    assert(channelUrlPayload("https://meshtastic.org/e/?add=true#CgMSAQE", out, sizeof(out)) == 5);
    // base64 with + and / and padding decodes too
    assert(channelUrlPayload("https://meshtastic.org/e/#Cg+/", out, sizeof(out)) == 3 && out[1] == 0x0F && out[2] == 0xBF);
    // Not channel links
    assert(channelUrlPayload("https://meshtastic.org/v/#CgMSAQE", out, sizeof(out)) < 0); // a contact link
    assert(channelUrlPayload("https://meshtastic.org/e/", out, sizeof(out)) < 0);
    assert(channelUrlPayload("https://meshtastic.org/e/#Cg*M", out, sizeof(out)) < 0);
    assert(channelUrlPayload("https://meshtastic.org/e/#CgMSAQESBggBOAFAAw", out, 4) < 0); // does not fit

    // A record with an ID, and a long (4-byte length) record
    m = uriRecord(0xC0, 0x03, "example.com/a", "id1");
    assert(ndefFirstUri(m.data(), m.size(), uri, sizeof(uri)) && !strcmp(uri, "http://example.com/a"));
    std::string longRest = "meshtastic.org/e/#" + std::string(300, 'A');
    m = uriRecord(0xC0, 0x04, longRest.c_str());
    assert(m[0] & 0x10 ? false : true);
    assert(ndefFirstUri(m.data(), m.size(), uri, sizeof(uri)) && strlen(uri) == 8 + longRest.size());
    assert(!ndefFirstUri(m.data(), m.size(), uri, 100)); // too long for the buffer

    // A text record first, then the link: the link is found
    std::vector<uint8_t> two = {0x91, 0x01, 0x05, 'T', 0x02, 'e', 'n', 'h', 'i'};
    auto link = uriRecord(0x40, 0x04, "meshtastic.org/e/#CgMSAQE");
    two.insert(two.end(), link.begin(), link.end());
    assert(ndefFirstUri(two.data(), two.size(), uri, sizeof(uri)) && !strcmp(uri, "https://meshtastic.org/e/#CgMSAQE"));

    // An absolute-URI record (TNF 3): the link is the type field
    const char *abs = "https://meshtastic.org/e/#CgMSAQE";
    std::vector<uint8_t> a = {0xD3, (uint8_t)strlen(abs), 0x00};
    a.insert(a.end(), abs, abs + strlen(abs));
    assert(ndefFirstUri(a.data(), a.size(), uri, sizeof(uri)) && !strcmp(uri, abs));

    // Damaged: lengths running past the end, empty, text only
    m = uriRecord(0xC0, 0x04, "meshtastic.org/e/#CgMSAQE");
    assert(!ndefFirstUri(m.data(), m.size() - 3, uri, sizeof(uri)));
    assert(!ndefFirstUri(m.data(), 0, uri, sizeof(uri)));
    std::vector<uint8_t> text = {0xD1, 0x01, 0x05, 'T', 0x02, 'e', 'n', 'h', 'i'};
    assert(!ndefFirstUri(text.data(), text.size(), uri, sizeof(uri)));
    // Random bytes never crash it
    unsigned seed = 7;
    for (int i = 0; i < 20000; i++) {
        uint8_t junk[64];
        const size_t len = (size_t)(i % 64);
        for (size_t k = 0; k < len; k++)
            junk[k] = (uint8_t)((seed = seed * 1103515245u + 12345u) >> 16);
        ndefFirstUri(junk, len, uri, sizeof(uri));
    }
    puts("nfc checks passed");
    return 0;
}
