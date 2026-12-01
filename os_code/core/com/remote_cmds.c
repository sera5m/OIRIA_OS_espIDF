#include "remote_cmds.h"
#include "hardware/drivers/sd_card/fs/fs_manager.h"
#include "hardware/drivers/sd_card/fs/fs_ext4.h"
#include "boot_mode_select.h"
#include "driver/uart.h"
#include "esp_log.h"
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

    if (strncasecmp(line, "/bootseq", 8) == 0) {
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
        } else {
            reply("err: /fs list|ext4|mount|eject\r\n");
        }
        return true;
    }

    return false;
}
