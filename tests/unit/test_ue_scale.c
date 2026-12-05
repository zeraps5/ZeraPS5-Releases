/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Unreal internal resolution (core/ue_scale.h): the device profile keeps its other
 * lines, loses the scale ones and gains a fixed screen percentage; the pak written
 * holds the file after its header and ends with a version 7 footer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "base/sha1.h"
#include "core/ue_scale.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

int main(void) {
    const char *in = "[PS5 DeviceProfile]\r\nDeviceType=PS5\r\n+CVars=r.SIE.PSSR.enable=0\r\n+CVars=r.fidelityfx.fsr.quality=4\r\n"
                     "+CVars=r.DynamicRes.OperationMode=2\r\n+CVars=r.SecondaryScreenPercentage.GameViewport=75\r\n"
                     "+CVars=r.ScreenPercentage=77\r\n-CVars=r.RayTracing.Reflections.ScreenPercentage=50\r\n\r\n"
                     "[Other]\r\n+CVars=r.ScreenPercentage=80\r\n";
    char out[1024];
    size_t n = ue_scale_profile(in, strlen(in), 50, 0, out, sizeof(out));
    CHECK(n && n == strlen(out));
    CHECK(strstr(out, "[PS5 DeviceProfile]\r\n+CVars=r.DynamicRes.OperationMode=0\r\n+CVars=r.ScreenPercentage=50\r\n"));
    CHECK(strstr(out, "DeviceType=PS5\r\n") && strstr(out, "r.SIE.PSSR.enable=0"));
    CHECK(!strstr(out, "fsr.quality") && !strstr(out, "OperationMode=2") && !strstr(out, "GameViewport"));
    CHECK(!strstr(out, "ScreenPercentage=77") && strstr(out, "-CVars=r.RayTracing.Reflections.ScreenPercentage=50\r\n"));
    CHECK(strstr(out, "[Other]\r\n+CVars=r.ScreenPercentage=80")); /* not a device profile: untouched */
    CHECK(ue_scale_profile(in, strlen(in), 50, 0, out, 40) == 0);

    /* a header on the last line still gets its lines */
    const char *last = "[PS5_Trinity DeviceProfile]";
    n = ue_scale_profile(last, strlen(last), 67, 0, out, sizeof(out));
    CHECK(n && !strcmp(out, "[PS5_Trinity DeviceProfile]\r\n+CVars=r.DynamicRes.OperationMode=0\r\n+CVars=r.ScreenPercentage=67\r\n"));

    /* a 1080p back buffer alone: the scale lines stay, the engine's back buffer size changes
     * (an earlier size line goes) */
    const char *bb = "[PS5 DeviceProfile]\r\n+CVars=r.ScreenPercentage=77\r\n+CVars=PS5.DefaultBackBufferWidth=3840\r\n";
    n = ue_scale_profile(bb, strlen(bb), 0, 1080, out, sizeof(out));
    CHECK(n && !strcmp(out, "[PS5 DeviceProfile]\r\n+CVars=PS5.DefaultBackBufferWidth=1920\r\n"
                            "+CVars=PS5.DefaultBackBufferHeight=1080\r\n+CVars=r.ScreenPercentage=77\r\n"));
    /* with a scale too */
    n = ue_scale_profile(bb, strlen(bb), 100, 1080, out, sizeof(out));
    CHECK(n && strstr(out, "+CVars=r.ScreenPercentage=100\r\n+CVars=PS5.DefaultBackBufferWidth=1920\r\n") &&
          !strstr(out, "=77") && !strstr(out, "=3840"));

    /* the saved settings: the engine's own 4K / 1080p sizes follow the back buffer, other
     * sizes, other keys and other sections stay */
    const char *gus = "[/Script/Engine.GameUserSettings]\r\nResolutionSizeX=3840\r\nResolutionSizeY=2160\r\n"
                      "LastUserConfirmedResolutionSizeX=3840\r\nDesiredScreenHeight=2160\r\nWindowPosX=3840\r\n"
                      "LastUserConfirmedDesiredScreenWidth=2560\r\n\r\n[ScalabilityGroups]\r\nResolutionSizeX=3840";
    n = ue_scale_settings(gus, strlen(gus), 1920, 1080, out, sizeof(out));
    CHECK(n && !strcmp(out, "[/Script/Engine.GameUserSettings]\r\nResolutionSizeX=1920\r\nResolutionSizeY=1080\r\n"
                            "LastUserConfirmedResolutionSizeX=1920\r\nDesiredScreenHeight=1080\r\nWindowPosX=3840\r\n"
                            "LastUserConfirmedDesiredScreenWidth=2560\r\n\r\n[ScalabilityGroups]\r\nResolutionSizeX=3840"));
    /* and back to 4K; a subclass section counts, a line without a plain number does not */
    const char *sub = "[/Script/Helios.HeliosGameUserSettings]\nResolutionSizeX=1920\nResolutionSizeY=1080x\n";
    n = ue_scale_settings(sub, strlen(sub), 3840, 2160, out, sizeof(out));
    CHECK(n && !strcmp(out, "[/Script/Helios.HeliosGameUserSettings]\nResolutionSizeX=3840\nResolutionSizeY=1080x\n"));
    CHECK(ue_scale_settings(gus, strlen(gus), 1920, 1080, out, 20) == 0);

    /* a save game: the tagged UInt32/Int sizes change in place, other values and other
     * names stay; not a save game: nothing */
    {
        uint8_t sav[256];
        size_t at = 0;
#define PUT(p, len) (memcpy(sav + at, p, len), at += len)
        PUT("GVAS", 4);
        const char *props[][3] = {{"ResolutionSizeX", "UInt32Property", "\x00\x0f\x00\x00"},
                                  {"LastUserConfirmedResolutionSizeY", "UInt32Property", "\x70\x08\x00\x00"},
                                  {"DesiredScreenWidth", "IntProperty", "\x00\x0a\x00\x00"},
                                  {"WindowPosX", "IntProperty", "\x00\x0f\x00\x00"}};
        for (int i = 0; i < 4; i++) {
            uint8_t l = (uint8_t)(strlen(props[i][0]) + 1), tl = (uint8_t)(strlen(props[i][1]) + 1);
            PUT(&l, 1), PUT("\0\0\0", 3), PUT(props[i][0], l), PUT(&tl, 1), PUT("\0\0\0", 3), PUT(props[i][1], tl);
            PUT("\x04\0\0\0\0\0\0\0\0", 9), PUT(props[i][2], 4);
        }
#undef PUT
        CHECK(ue_scale_save(sav, at, 1920, 1080) == 2);
        const uint8_t *p = (const uint8_t *)memchr(sav, 'R', at);
        CHECK(p && rd32(p + 16 + 4 + 15 + 9) == 1920);
        CHECK(ue_scale_save(sav, at, 1920, 1080) == 0);              /* already right */
        CHECK(ue_scale_save(sav, at, 3840, 2160) == 2);              /* 2560 and WindowPosX untouched */
        sav[0] = 'X';
        CHECK(ue_scale_save(sav, at, 1920, 1080) == 0);

        /* a cvar map entry "r.setres" = "3840x2160" */
        static const uint8_t map[] = "GVAS\x09\0\0\0r.setres\0\x0a\0\0\0" "3840x2160\0";
        uint8_t m[sizeof(map)];
        memcpy(m, map, sizeof(map));
        CHECK(ue_scale_save(m, sizeof(m) - 1, 1920, 1080) == 1 && !memcmp(m + 21, "1920x1080", 10));
        CHECK(ue_scale_save(m, sizeof(m) - 1, 1920, 1080) == 0);
    }

    /* a UTF-8 BOM before the first header; a fixed r.SetRes follows the back buffer */
    const char *bom = "\xEF\xBB\xBF[PS5 DeviceProfile]\r\n+CVars=r.SetRes=3840x2160f\r\nDeviceType=PS5\r\n";
    n = ue_scale_profile(bom, strlen(bom), 0, 1080, out, sizeof(out));
    CHECK(n && !strcmp(out, "\xEF\xBB\xBF[PS5 DeviceProfile]\r\n+CVars=PS5.DefaultBackBufferWidth=1920\r\n"
                            "+CVars=PS5.DefaultBackBufferHeight=1080\r\n+CVars=r.SetRes=1920x1080f\r\nDeviceType=PS5\r\n"));

    uint8_t toc[144];
    ue_scale_utoc(toc);
    CHECK(!memcmp(toc, "-==--==--==--==-", 16) && toc[16] == 8 && rd32(toc + 20) == 144 && rd32(toc + 24) == 0 &&
          rd32(toc + 44) == 65536 && rd32(toc + 52) == 1 && toc[80] == 0);

    size_t size = 0;
    const char *data = "hello";
    uint8_t *pak = ue_scale_pak("Atlas/Config/PS5/PS5DeviceProfiles.ini", data, 5, &size);
    CHECK(pak && size > 61);
    CHECK(!memcmp(pak + 53, "hello", 5));                       /* after the 53-byte entry header */
    const uint8_t *foot = pak + size - 61;
    CHECK(rd32(foot + 17) == 0x5A6F12E1u && rd32(foot + 21) == 7 && foot[16] == 0);
    uint32_t index_at = rd32(foot + 25), index_size = rd32(foot + 33);
    CHECK(index_at == 58 && index_at + index_size == size - 61);
    uint8_t hash[20];
    sha1(pak + index_at, index_size, hash);
    CHECK(!memcmp(hash, foot + 41, 20));
    CHECK(rd32(pak + index_at) == 10 && !memcmp(pak + index_at + 4, "../../../", 10));
    free(pak);
    printf("ue scale: ok\n");
    return 0;
}
