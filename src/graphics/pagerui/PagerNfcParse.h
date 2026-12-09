// Reading a Meshtastic channel link off an NFC tag: the NDEF and URL parsing, kept free of the firmware so
// the PC tests can run it.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace pagerui
{
// The first link in an NDEF message: a well-known URI record ("U", with its prefix byte expanded) or an
// absolute-URI record. False if the message holds none, or it does not fit in uri.
bool ndefFirstUri(const uint8_t *msg, size_t len, char *uri, size_t n);

// The bytes of a Meshtastic channel link (https://meshtastic.org/e/#..., also with ?add=true): the part
// after '#', base64url-decoded. These are an encoded ChannelSet. -1 if uri is not a channel link or the
// part does not decode.
int channelUrlPayload(const char *uri, uint8_t *out, size_t cap);
} // namespace pagerui
