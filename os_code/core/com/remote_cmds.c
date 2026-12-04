#include "remote_cmds.h"
#include "hardware/drivers/sd_card/fs/fs_manager.h"
#include "hardware/drivers/sd_card/fs/fs_ext4.h"
#include "hardware/drivers/sd_card/fs/fs_ntfs.h"
#include "hardware/drivers/sd_card/fs/fs_reformat.h"
#include "hardware/drivers/sd_card/fs/fs_query.h"
#include "hardware/drivers/sd_card/fs/fs_http.h"
#include "hardware/drivers/sd_card/fs/fs_sys.h"
#include "boot_mode_select.h"
#include "driver/uart.h"
#include "esp_log.h"
extern int sensor_tests_run(void);
#include <string.h>
#include <stdio.h>


/* Last scanned volume. Boot fills this. /fs reads it. */
static fs_volume_t* s_last_vol = NULL;
void fs_set_last_volume(fs_volume_t* v) { s_last_vol = v; }

static const char *TAG = "remote";

static void reply(const char *s)
{
#if defined(CONFIG_ESP_CONSOLE_UART_NUM)
    uart_write_bytes((uart_port_t)CONFIG_ESP_CONSOLE_UART_NUM, s, strlen(s));
#else
    (void)s;
#endif
}

// Runtime commands the phone link sends.
// /bootseq ... is handled by the early path; we forward it.
// /sensor accel|temp|hr|spo2 returns a one-line reading or "na".
bool remote_handle_line(const char *line)
{
    if (!line || line[0] != '/') return false;

    if (strncasecmp(line, "/sensortest", 11) == 0) {
        char b[32];
        snprintf(b, sizeof(b), "sensor tests: %d failed\r\n", sensor_tests_run());
        reply(b);
    } else if (strncasecmp(line, "/bootseq", 8) == 0) {
        boot_role_t r = BOOT_ROLE_SOLO;
        boot_serial_handle_line(line, &r);
        return true;
    }

    if (strncasecmp(line, "/sensor", 7) == 0) {
        const char *p = line + 7;
        while (*p == ' ') p++;

        // Drivers are not globally linked yet. Reply with the
        // shape the phone expects so the path is real.
        if (strncasecmp(p, "accel", 5) == 0) {
            reply("sensor accel x=na y=na z=na\r\n");
        } else if (strncasecmp(p, "temp", 4) == 0) {
            reply("sensor temp c=na\r\n");
        } else if (strncasecmp(p, "hr", 2) == 0) {
            reply("sensor hr bpm=na\r\n");
        } else if (strncasecmp(p, "spo2", 4) == 0) {
            reply("sensor spo2 pct=na\r\n");
        } else {
            reply("err: /sensor accel|temp|hr|spo2\r\n");
        }
        return true;
    }


    if (strncasecmp(line, "/fs", 3) == 0) {
        const char *p = line + 3;
        while (*p == ' ') p++;
        if (!s_last_vol) { reply("fs: no card scanned\r\n"); return true; }
        if (strncasecmp(p, "list", 4) == 0 || *p == 0) {
            char buf[768];
            fs_list(s_last_vol, buf, sizeof(buf));
            reply(buf);
            reply("\r\n");
        } else if (strncasecmp(p, "ext4", 4) == 0) {
            for (int i = 0; i < s_last_vol->table.count; ++i) {
                if (s_last_vol->table.parts[i].fs == FS_EXT4) {
                    fs_ext4_info_t info;
                    fs_ext4_read_super(s_last_vol, &s_last_vol->table.parts[i], &info);
                    char linebuf[128];
                    snprintf(linebuf, sizeof(linebuf),
                             "ext4 part %d state=%s blocks=%u label=%.16s\r\n",
                             i, fs_ext4_state_name(info.state), info.block_count, info.label);
                    reply(linebuf);
                    fs_ext4_dir_t dir;
                    if (fs_ext4_list_root(s_last_vol, &s_last_vol->table.parts[i], &dir) == ESP_OK) {
                        for (int e = 0; e < dir.count; ++e) {
                            snprintf(linebuf, sizeof(linebuf), "  %s\r\n", dir.entries[e].name);
                            reply(linebuf);
                        }
                    }
                }
            }
        } else if (strncasecmp(p, "mount", 5) == 0) {
            const char *t = p + 5; while (*t == ' ') t++;
            esp_err_t e = fs_mount(s_last_vol, *t ? t : "sd");
            reply(e == ESP_OK ? "fs: mounted\r\n" : "fs: mount failed\r\n");
        } else if (strncasecmp(p, "eject", 5) == 0) {
            const char *t = p + 5; while (*t == ' ') t++;
            esp_err_t e = fs_eject(s_last_vol, *t ? t : "sd");
            reply(e == ESP_OK ? "fs: ejected\r\n" : "fs: eject failed\r\n");
        } else if (strncasecmp(p, "reformat", 8) == 0) {
            const char *t = p + 8; while (*t == ' ') t++;
            fs_type_t to = FS_FAT32;
            if (strncasecmp(t, "fat16", 5) == 0) to = FS_FAT16;
            else if (strncasecmp(t, "fat12", 5) == 0) to = FS_FAT12;
            esp_err_t e = fs_reformat_wipe("sd", to);
            reply(e == ESP_OK ? "fs: reformat done\r\n" : "fs: reformat failed\r\n");
        } else if (strncasecmp(p, "query", 5) == 0) {
            const char *t = p + 5; while (*t == ' ') t++;
            OFV_Mode mode = OFV_COUNT;
            uint32_t tags = 0;
            const char *name = NULL;
            if (strncasecmp(t, "type:", 5) == 0) {
                t += 5;
                if (strncasecmp(t, "img", 3) == 0) mode = OFV_IMG;
                else if (strncasecmp(t, "txt", 3) == 0) mode = OFV_TXT;
                else if (strncasecmp(t, "audio", 5) == 0) mode = OFV_AUDIO;
                else if (strncasecmp(t, "video", 5) == 0) mode = OFV_VIDEO;
            } else if (strncasecmp(t, "tag:", 4) == 0) {
                t += 4;
                if (strncasecmp(t, "sensitive", 9) == 0) tags = fsattr_sensitive;
                else if (strncasecmp(t, "system", 6) == 0) tags = fsattr_system;
                else if (strncasecmp(t, "heavy", 5) == 0) tags = fsattr_heavy;
                else if (strncasecmp(t, "code", 4) == 0) tags = fsattr_code;
            } else if (*t) {
                name = t;
            }
            fs_query_hit_t hits[16];
            int n = fs_query("/sdcard", name, mode, tags, hits, 16);
            if (n == 0) reply("fs: no matches\r\n");
            for (int i = 0; i < n; ++i) {
                char linebuf[200];
                snprintf(linebuf, sizeof(linebuf), "%s\r\n", hits[i].path);
                reply(linebuf);
            }
        } else if (strncasecmp(p, "get", 3) == 0) {
            const char *t = p + 3; while (*t == ' ') t++;
            const char *sp = strchr(t, ' ');
            if (!sp) { reply("err: /fs get <url> <path>\r\n"); }
            else {
                char url[160];
                int ulen = (int)(sp - t);
                if (ulen > 159) ulen = 159;
                memcpy(url, t, ulen); url[ulen] = 0;
                const char *dest = sp + 1;
                while (*dest == ' ') dest++;
                esp_err_t e = fs_http_get(url, dest);
                reply(e == ESP_OK ? "fs: got\r\n" : "fs: get failed\r\n");
            }
        } else if (strncasecmp(p, "ntfs", 4) == 0) {
            if (!fs_ntfs_mounted()) { reply("fs: ntfs not mounted\r\n"); }
            else {
                ntfs_dir_t dir;
                if (fs_ntfs_list_root(&dir) != ESP_OK) reply("fs: ntfs list failed\r\n");
                else for (int i = 0; i < dir.count; ++i) {
                    char linebuf[96];
                    snprintf(linebuf, sizeof(linebuf), "%s %llu\r\n",
                             dir.entries[i].name, (unsigned long long)dir.entries[i].size);
                    reply(linebuf);
                }
            }
        } else if (strncasecmp(p, "sys", 3) == 0) {
            reply(fs_sys_mounted() ? "fs: /sys mounted\r\n" : "fs: /sys absent\r\n");
        } else {
            reply("err: /fs list|ext4|mount|eject|reformat|query|get|sys|ntfs\r\n");
        }
        return true;
    }

    return false;
}
