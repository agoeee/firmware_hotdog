#include "PagerSettings.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
using namespace pagerui;

static lgfx::LGFX_Sprite c;
static int shots = 0;

static void shot(App &a, const char *name, uint32_t t)
{
    a.tick(t);
    a.draw(c);
    char path[64];
    snprintf(path, sizeof(path), "s_%02d_%s.ppm", shots++, name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n480 222\n255\n");
    for (int y = 0; y < 222; y++)
        for (int x = 0; x < 480; x++) {
            auto p = c.readPixelRGB(x, y);
            uint8_t v[3] = {p.r, p.g, p.b};
            fwrite(v, 1, 3, f);
        }
    fclose(f);
}

struct Fake : SettingsBackend {
    Staged device{};
    int applied = 0, actions = 0, lastAction = 0;
    uint32_t fired = 0; // every action id that reached the firmware
    bool keepsRegion = false, restarts = true; // refuses a new region, as the firmware does for one it cannot use
    bool configChanged = false, channelChanged = false, ownerChanged = false;
    Fake()
    {
        memset(&device, 0, sizeof(device));
        device.config.lora.region = meshtastic_Config_LoRaConfig_RegionCode_US;
        device.config.lora.use_preset = true;
        device.config.lora.hop_limit = 3;
        device.config.lora.tx_enabled = true;
        device.config.bluetooth.enabled = true;
        device.config.display.screen_on_secs = 600;
        strcpy(device.owner.long_name, "Base Camp");
        strcpy(device.owner.short_name, "BASE");
        device.channel[0].role = meshtastic_Channel_Role_PRIMARY;
        device.channel[0].has_settings = true;
        device.channel[0].settings.psk.size = 1;
        device.channel[0].settings.psk.bytes[0] = 1;
        for (int i = 0; i < CHANNELS; i++)
            device.channel[i].index = i;
    }
    void load(Staged &out) override { memcpy(&out, &device, sizeof(out)); }
    bool apply(const Staged &live, const Staged &st, char *msg, size_t n) override
    {
        applied++;
        configChanged = memcmp(&live.config, &st.config, sizeof(st.config)) != 0;
        ownerChanged = memcmp(&live.owner, &st.owner, sizeof(st.owner)) != 0;
        channelChanged = memcmp(live.channel, st.channel, sizeof(st.channel)) != 0;
        memcpy(&device, &st, sizeof(device));
        if (keepsRegion)
            device.config.lora.region = live.config.lora.region;
        return restarts && (configChanged || ownerChanged);
    }
    void action(int id) override
    {
        actions++;
        lastAction = id;
        fired |= 1u << id;
    }
    void info(int id, char *buf, size_t n) override { snprintf(buf, n, "info %d", id); }
    void randomBytes(uint8_t *buf, size_t n) override
    {
        for (size_t i = 0; i < n; i++)
            buf[i] = (uint8_t)(i * 37 + 11);
    }
};

static void keys(App &a, Key k, int times = 1)
{
    for (int i = 0; i < times; i++)
        a.input(k);
}
static void type(App &a, const char *s)
{
    for (; *s; s++)
        a.input(Key::Char, *s);
}

int main()
{
    char err[128];
    if (!Settings::checkTables(err, sizeof(err))) {
        printf("table check failed: %s\n", err);
        return 1;
    }
    printf("staged settings: %zu bytes\n", sizeof(Staged));

    c.setColorDepth(16);
    assert(c.createSprite(480, 222));
    Fake fake;
    Settings settings(fake);
    App a;
    a.settings = &settings;
    strcpy(a.model.name, "Base Camp");
    strcpy(a.model.clock, "9:41");
    a.model.battery = 87;

    a.input(Key::Press); // unlock
    assert(a.screen() == Screen::Home);
    a.input(Key::Char, 's');
    assert(a.screen() == Screen::Settings && settings.depth() == 0);
    shot(a, "root", 1000);

    // root rows (no unsaved changes, so no Save row): User, LoRa, Channels...
    keys(a, Key::Next, 3); // Theme, Text size, User, LoRa radio
    a.input(Key::Press);
    assert(settings.depth() == 1);
    shot(a, "lora", 1100);

    // Region is the first row: pick EU_868 from the list
    a.input(Key::Press);
    assert(settings.editing());
    shot(a, "region_picker", 1200);
    keys(a, Key::Next, 2); // US -> EU_433 -> EU_868
    a.input(Key::Press);
    assert(!settings.editing());
    assert(settings.staged().config.lora.region == meshtastic_Config_LoRaConfig_RegionCode_EU_868);
    assert(settings.changes() == 1);

    // Hop limit: row 4 with preset on (Region, Use preset, Preset, Coding rate, Hop limit)
    keys(a, Key::Next, 4);
    a.input(Key::Press);
    assert(settings.editing());
    keys(a, Key::Back, 2); // erase "3", then Back on an empty entry cancels
    assert(!settings.editing() && settings.depth() == 1);
    a.input(Key::Press);
    keys(a, Key::Back);
    type(a, "9");
    a.input(Key::Press); // out of range: stays in the editor with a notice
    assert(settings.editing() && strstr(settings.notice(), "0 to 7"));
    shot(a, "hop_error", 1300);
    keys(a, Key::Back);
    type(a, "5");
    a.input(Key::Press);
    assert(!settings.editing() && settings.staged().config.lora.hop_limit == 5);
    // wheel nudges numbers while editing
    a.input(Key::Press);
    keys(a, Key::Next, 4); // 5 -> 7 (clamped)
    a.input(Key::Press);
    assert(settings.staged().config.lora.hop_limit == 7);
    assert(settings.changes() == 2);
    shot(a, "lora_changed", 1400);

    // Turning the preset off shows bandwidth and spreading factor
    keys(a, Key::Prev, 10);
    keys(a, Key::Next); // Use preset
    a.input(Key::Press);
    assert(!settings.staged().config.lora.use_preset);
    shot(a, "lora_manual", 1500);
    a.input(Key::Press); // back on
    assert(settings.changes() == 2);

    // Back to root: the Save row is there now
    a.input(Key::Back);
    assert(settings.depth() == 0);
    shot(a, "root_unsaved", 1600);

    // User: rename
    keys(a, Key::Prev, 20);
    keys(a, Key::Next, 3); // Save, Theme, Text size, User
    a.input(Key::Press);
    a.input(Key::Press);   // Long name
    keys(a, Key::Back, 4); // "Base Camp" -> "Base "
    type(a, "Dog");
    shot(a, "name_edit", 1700);
    a.input(Key::Press);
    assert(strcmp(settings.staged().owner.long_name, "Base Dog") == 0);
    // too long
    a.input(Key::Press);
    type(a, " with a name far too long");
    assert(strlen(settings.staged().owner.long_name) <= 24);
    a.input(Key::Cancel);
    assert(strcmp(settings.staged().owner.long_name, "Base Dog") == 0);
    a.input(Key::Back);

    // Channels: switch channel 2 on; it must get a private key
    keys(a, Key::Prev, 20);
    keys(a, Key::Next, 5); // Save, Theme, Text size, User, LoRa, Channels
    a.input(Key::Press);
    shot(a, "channels", 1800);
    keys(a, Key::Next); // channel 2
    a.input(Key::Press);
    assert(settings.page() != 0);
    shot(a, "channel2_off", 1900);
    a.input(Key::Press); // role picker
    keys(a, Key::Next);
    a.input(Key::Press);
    assert(settings.staged().channel[1].role == meshtastic_Channel_Role_SECONDARY);
    assert(settings.staged().channel[1].settings.psk.size == 32);
    keys(a, Key::Next); // name
    a.input(Key::Press);
    type(a, "Family");
    a.input(Key::Press);
    keys(a, Key::Next, 2); // Key, Position
    a.input(Key::Press);
    keys(a, Key::Next, 3);
    a.input(Key::Press);
    assert(settings.staged().channel[1].settings.has_module_settings);
    shot(a, "channel2_on", 2000);
    keys(a, Key::Back, 2);

    // Maintenance actions ask first
    keys(a, Key::Next, 20); // the last rows: Maintenance, About
    a.input(Key::Prev);
    a.input(Key::Press); // Maintenance
    shot(a, "maintenance", 2050);
    a.input(Key::Press); // Back up settings, the first row without WiFi
    shot(a, "confirm_backup", 2100);
    assert(fake.actions == 0);
    a.input(Key::Back);
    assert(fake.actions == 0);
    a.input(Key::Press);
    a.input(Key::Press);
    assert(fake.actions == 1 && fake.lastAction == ACT_BACKUP);
    a.input(Key::Back);
    // Restart and Shut down live at the end of About, and ask first
    a.input(Key::Next);
    a.input(Key::Press); // About
    keys(a, Key::Next, 30);
    shot(a, "about_power", 2150);
    a.input(Key::Press); // Shut down
    assert(fake.actions == 1 && settings.editing());
    a.input(Key::Back);
    a.input(Key::Prev);
    a.input(Key::Press);
    a.input(Key::Press); // Restart
    assert(fake.actions == 2 && fake.lastAction == ACT_REBOOT);
    a.input(Key::Back);

    // Leaving with changes asks; choose Save
    const int before = settings.changes();
    assert(before >= 5);
    a.input(Key::Back);
    assert(settings.editing());
    shot(a, "exit_prompt", 2200);
    a.input(Key::Press); // Save and apply
    assert(fake.applied == 1 && fake.configChanged && fake.ownerChanged && fake.channelChanged);
    shot(a, "saved", 2300);

    // Safeguards from review
    {
        Fake dev;
        Settings st(dev);
        App d;
        d.settings = &st;
        d.input(Key::Press);
        d.input(Key::Char, 's');
        keys(d, Key::Next, 2); // Theme, Text size, User
        keys(d, Key::Press);   // User
        keys(d, Key::Press);   // Long name
        keys(d, Key::Back, 9); // erase "Base Camp"
        type(d, "   ");
        d.input(Key::Press);
        assert(st.editing() && strstr(st.notice(), "blank"));
        d.input(Key::Cancel);
        keys(d, Key::Next, 2); // Unmessageable
        d.input(Key::Press);
        assert(st.changes() == 1);
        // meanwhile the phone changes the hop limit and the device gets new keys
        dev.device.config.lora.hop_limit = 6;
        dev.device.config.security.private_key.size = 32;
        dev.device.config.security.private_key.bytes[0] = 0xAB;
        d.input(Key::Back);
        d.input(Key::Back);  // exit prompt
        d.input(Key::Press); // save
        assert(dev.applied == 1);
        assert(dev.device.owner.is_unmessagable && dev.device.owner.has_is_unmessagable);
        assert(dev.device.config.lora.hop_limit == 6);                   // not reverted
        assert(dev.device.config.security.private_key.bytes[0] == 0xAB); // not reverted

        // a managed node refuses local saves
        Fake mgd;
        mgd.device.config.security.is_managed = true;
        Settings sm(mgd);
        App e;
        e.settings = &sm;
        e.input(Key::Press);
        e.input(Key::Char, 's');
        keys(e, Key::Next, 2); // User
        e.input(Key::Press);
        keys(e, Key::Next, 2);
        e.input(Key::Press);
        e.input(Key::Back);
        keys(e, Key::Prev, 20);
        e.input(Key::Press); // Save row
        assert(mgd.applied == 0 && strstr(sm.notice(), "managed"));

        // the key picker starts on "keep current"
        Fake k;
        Settings sk(k);
        App g;
        g.settings = &sk;
        g.input(Key::Press);
        g.input(Key::Char, 's');
        keys(g, Key::Next, 4); // Text size, User, LoRa, Channels
        g.input(Key::Press);
        g.input(Key::Press); // channel 1
        keys(g, Key::Next);  // Key (no role row on channel 1)
        g.input(Key::Press);
        g.input(Key::Press);
        assert(sk.changes() == 0 && sk.staged().channel[0].settings.psk.bytes[0] == 1);
        // enabling then disabling channel 2 leaves nothing to save
        g.input(Key::Back);
        g.input(Key::Next);
        g.input(Key::Press);
        g.input(Key::Press);
        g.input(Key::Next);
        g.input(Key::Press); // Secondary
        assert(sk.changes() > 0);
        g.input(Key::Press);
        g.input(Key::Prev);
        g.input(Key::Press); // Disabled
        assert(sk.changes() == 0);
        puts("safeguards ok");
    }

    // A value the firmware does not take is named, and leaving stays to show it
    for (const bool restarts : {false, true}) {
        Fake no;
        no.keepsRegion = true;
        no.restarts = restarts;
        Settings s(no);
        App d;
        d.settings = &s;
        d.input(Key::Press);
        d.input(Key::Char, 's');
        keys(d, Key::Next, 3);
        d.input(Key::Press); // LoRa radio
        d.input(Key::Press); // Region
        keys(d, Key::Next, 2);
        d.input(Key::Press);
        assert(s.changes() == 1);
        d.input(Key::Back);
        d.input(Key::Back);  // exit prompt
        d.input(Key::Press); // save
        assert(no.applied == 1 && d.screen() == Screen::Settings);
        assert(strstr(s.notice(), "not accepted: Region") && (strstr(s.notice(), "restarting") != nullptr) == restarts);
        if (!restarts) // back to what the device has, nothing left to save
            assert(s.changes() == 0 && s.staged().config.lora.region == meshtastic_Config_LoRaConfig_RegionCode_US);
    }

    // Large text
    {
        largeText = true;
        Fake lf;
        Settings ls(lf);
        App big;
        big.settings = &ls;
        big.input(Key::Press);
        big.input(Key::Char, 's');
        shot(big, "large_root", 3000);
        keys(big, Key::Next, 3);
        big.input(Key::Press);
        shot(big, "large_lora", 3100);
        big.input(Key::Press);
        shot(big, "large_picker", 3200);
        largeText = false;
    }

    // Walk every row of every page: open it, confirm or commit what it asks, come back. Every action in the
    // tables must reach the firmware, and every page must be reachable without getting stuck.
    {
        wifiOnline = true; // Update over WiFi shows only with WiFi up
        Fake walkFake;
        Settings w(walkFake);
        w.open();
        int pagesSeen = 0, rowsSeen = 0;
        struct Walker {
            Settings &w;
            int &pages, &rowsSeen;
            void go(int d, uint32_t &t)
            {
                pages++;
                for (int i = 0; i < w.rowCount() && i < 64; i++) {
                    while (w.index() > i)
                        w.input(Key::Prev, 0, t);
                    while (w.index() < i)
                        w.input(Key::Next, 0, t);
                    assert(w.index() == i);
                    rowsSeen++;
                    w.input(Key::Press, 0, t += 50);
                    if (w.depth() > d) {
                        if (d < 3)
                            go(d + 1, t);
                        for (int k = 0; k < 8 && w.depth() > d; k++)
                            w.input(Key::Back, 0, t += 50);
                        assert(w.depth() == d);
                    } else if (w.editing()) {
                        w.input(Key::Press, 0, t += 50); // confirm an action, take a pick, commit an edit
                        for (int k = 0; k < 4 && w.editing(); k++)
                            w.input(Key::Cancel, 0, t += 50);
                        assert(!w.editing());
                    }
                    w.draw(c, t);
                }
            }
        } walker{w, pagesSeen, rowsSeen};
        uint32_t t = 5000;
        walker.go(0, t);
        printf("walk: %d pages, %d rows, %d actions, %d saves\n", pagesSeen, rowsSeen, walkFake.actions, walkFake.applied);
        for (int id = ACT_REBOOT; id <= ACT_NFC_JOIN; id++) {
            if (!(walkFake.fired & (1u << id)))
                printf("action %d never reached the firmware\n", id);
            assert(walkFake.fired & (1u << id));
        }
        // without WiFi the update menu is not offered at all
        wifiOnline = false;
        Fake offline;
        Settings w2(offline);
        w2.open();
        Walker again{w2, pagesSeen, rowsSeen};
        uint32_t t2 = 90000;
        again.go(0, t2);
        assert(!(offline.fired & (1u << ACT_WIFI_UPDATE)) && !(offline.fired & (1u << ACT_WIFI_CHECK)));
        assert(offline.fired & (1u << ACT_REBOOT));
    }

    {
        Fake exact;
        exact.device.config.lora.override_frequency = 906.87543f;
        Settings s(exact);
        s.open();
        for (int i = 0; i < 3; i++)
            s.input(Key::Next, 0, 1000);
        s.input(Key::Press, 0, 1000); // LoRa radio
        for (int i = 0; i < 4; i++)
            s.input(Key::Next, 0, 1000);
        s.input(Key::Press, 0, 1000); // Hop limit
        for (int i = 0; i < 19; i++)
            s.input(Key::Char, '9', 1000);
        s.input(Key::Next, 0, 1000); // the wheel on a number far too long to hold
        s.input(Key::Press, 0, 1000);
        assert(!s.editing() && s.staged().config.lora.hop_limit == 7);
        while (s.index() != 10)
            s.input(Key::Next, 0, 1000);
        const int before = s.changes();
        s.input(Key::Press, 0, 1000); // Override frequency, shown as 906.875
        assert(s.editing());
        s.input(Key::Press, 0, 1000);
        assert(!s.editing() && s.changes() == before); // opened and closed: not a change
    }

    // Every page renders, every row can be visited, random input never breaks anything
    Fake fresh;
    Settings s2(fresh);
    App b;
    b.settings = &s2;
    b.input(Key::Press);
    b.input(Key::Char, 's');
    srand(7);
    for (int i = 0; i < 30000; i++) {
        const int r = rand() % 100;
        Key k = r < 35   ? Key::Next
                : r < 50 ? Key::Prev
                : r < 75 ? Key::Press
                : r < 85 ? Key::Back
                : r < 88 ? Key::Cancel
                         : Key::Char;
        if (b.screen() != Screen::Settings) {
            b.input(Key::Char, 's');
            continue;
        }
        b.input(k, "0123456789.-abc "[rand() % 16]);
        if (i % 7 == 0) {
            b.tick(3000 + i * 10);
            b.draw(c);
        }
        char e2[128];
        assert(Settings::checkTables(e2, sizeof(e2)));
    }
    printf("fuzz: %d saves, %d actions\n", fresh.applied, fresh.actions);
    puts("settings checks passed");
}
