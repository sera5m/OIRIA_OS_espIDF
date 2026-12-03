#include "hardware/drivers/sd_card/d_sdc.h" //file mode

//enums for comunication type
typedef enum {
    COMM_NONE = 0,

    /* Wireless, ESP32-S3 built-in */
    COMM_WIFI_STA,          /* join an AP (toplethos httpd, NTP) */
    COMM_WIFI_AP,           /* watch hosts its own AP */
    COMM_ESPNOW,            /* peer-to-peer, no AP */
    COMM_BLE,               /* ble_link.c, phone/companion */
    COMM_BLE_MESH,          /* DEVICE TO DEVICES */

    /* Wireless, external chips */
    COMM_LORA,              /* SX1262, 915 MHz, hrs_lora.h */
    COMM_NFC,               /* PN532 */
    COMM_IR,                /* VSMY2940G, 38 kHz via RMT. both rx and tx */
    COMM_SUBG,              /* CC1101. HANDLED BY RADIOLIB */

    /* Wired */
    COMM_USB_SERIAL,        /* USB-CDC, hrs_usb_ser.h */
    COMM_USB_HID,
    COMM_USB_MSC,           /* expose SD as a drive */
    COMM_UART_COLLECTIVE,   /* rs_collective_uart.c, second chip / pogo */
    COMM_POGO,              /* J6/J8 pogo pins, raw GPIO/I2S */

    COMM_COUNT
} msg_comm_type_t;

//enums for format of messages (incoming and outcoming)
typedef enum {
    FORMAT_NONE = 0,

    FORMAT_JSON,            /* JSON, for web and companion */
    FORMAT_CBOR,
    FORMAT_BINARY,          /* binary, for radio and pogo */
    FORMAT_CSV,             /* CSV, for SD card logging */

    FORMAT_COUNT
} format_type_t;

//map: {type, worst case speed, best case speed, typical speed} all in uint32 bps
typedef struct {
    msg_comm_type_t type;
    uint32_t worst_bps;
    uint32_t best_bps;
    uint32_t typical_bps;
} comm_speed_t;

//estimates, replace with measured numbers. 0 = unknown
static const comm_speed_t TransmitterSpeeds[COMM_COUNT] = {
    [COMM_NONE]            = { COMM_NONE,                  0,          0,         0 },
    [COMM_WIFI_STA]        = { COMM_WIFI_STA,        1000000,   20000000,   8000000 },
    [COMM_WIFI_AP]         = { COMM_WIFI_AP,         1000000,   20000000,   8000000 },
    [COMM_ESPNOW]          = { COMM_ESPNOW,           100000,    1000000,    250000 }, //250B frames, rate limited
    [COMM_BLE]             = { COMM_BLE,               20000,    1300000,    100000 }, //2M PHY best case
    [COMM_BLE_MESH]        = { COMM_BLE_MESH,            500,      10000,      2000 }, //mesh is SLOW, text only realistically
    [COMM_LORA]            = { COMM_LORA,                290,      62500,      1800 }, //SF12/125k .. SF5/500k, typ SF9/125k
    [COMM_NFC]             = { COMM_NFC,              106000,     424000,    106000 }, //only while tapped
    [COMM_IR]              = { COMM_IR,                  300,       4000,      1000 }, //NEC-ish, line of sight
    [COMM_SUBG]            = { COMM_SUBG,                600,     500000,     38400 }, //CC1101 configurable
    [COMM_USB_SERIAL]      = { COMM_USB_SERIAL,       500000,    8000000,   2000000 }, //full speed 12M bus
    [COMM_USB_HID]         = { COMM_USB_HID,           64000,     512000,     64000 }, //64B per 1ms report max
    [COMM_USB_MSC]         = { COMM_USB_MSC,         1000000,    8000000,   4000000 }, //SD card bound
    [COMM_UART_COLLECTIVE] = { COMM_UART_COLLECTIVE,  115200,    5000000,    921600 }, //baud dependent
    [COMM_POGO]            = { COMM_POGO,                  0,          0,         0 }, //TBD, depends what you clock over it
};

//map: {type, best case, worst case, typical} one-way latency, uint32 microseconds. 0 = unknown
typedef struct {
    msg_comm_type_t type;
    uint32_t best_us;
    uint32_t worst_us;
    uint32_t typical_us;
} comm_latency_t;

static const comm_latency_t TransmitterLatency[COMM_COUNT] = {
    [COMM_NONE]            = { COMM_NONE,                 0,          0,        0 }, //what do you fucking think 
    [COMM_WIFI_STA]        = { COMM_WIFI_STA,          2000,     300000,    20000 }, //AP + internet hops, modem sleep adds ~100ms
    [COMM_WIFI_AP]         = { COMM_WIFI_AP,           1000,     100000,     5000 }, //local only
    [COMM_ESPNOW]          = { COMM_ESPNOW,             500,      20000,     2000 }, //no handshake, very fast
    [COMM_BLE]             = { COMM_BLE,               7500,    4000000,    50000 }, //connection interval bound (7.5ms..4s)
    [COMM_BLE_MESH]        = { COMM_BLE_MESH,         50000,   10000000,   500000 }, //per hop, relays + retransmits
    [COMM_LORA]            = { COMM_LORA,              5000,   10000000,   400000 }, //time on air: SF5 tiny pkt .. SF12 + duty wait
    [COMM_NFC]             = { COMM_NFC,               5000,    1000000,    50000 }, //after tap detected; tap itself is human time
    [COMM_IR]              = { COMM_IR,               30000,     500000,   100000 }, //NEC frame ~67ms (haha siix seeevennn)
    [COMM_SUBG]            = { COMM_SUBG,              2000,    2000000,    50000 }, //CC1101 data rate dependent
    [COMM_USB_SERIAL]      = { COMM_USB_SERIAL,         125,      10000,     1000 }, //1ms USB frame
    [COMM_USB_HID]         = { COMM_USB_HID,           1000,      10000,     1000 }, //poll interval
    [COMM_USB_MSC]         = { COMM_USB_MSC,           1000,     500000,    10000 }, //SD write stalls dominate
    [COMM_UART_COLLECTIVE] = { COMM_UART_COLLECTIVE,     10,       5000,      200 }, //baud + task wake
    [COMM_POGO]            = { COMM_POGO,                 0,          0,        0 }, //TBD
};

//file system determines what is what. we should later replace this with a real map of attatch types with the fs to unify

typedef enum {
    YAP_NO = 0,       //can't, not even with override (default for unset cells)
    YAP_OK,           //fine
    YAP_OVERRIDE,     //possible but slow/dumb, user has to confirm (image over lora)
} yap_Attatchment_compat_t;

//maybe we check fs_attribs in d_sdc.h to see more hints. i guess if it's heavy we can flag for slow com types

//compatmap: what extensions can be sent over what messanger mode
//index: yap_compat[protocol][OFV_Mode]. unset = YAP_NO
static const uint8_t yap_compat[COMM_COUNT][OFV_COUNT] = {
    [COMM_WIFI_STA] = {
        [OFV_TXT]=YAP_OK, [OFV_WEBPAGE]=YAP_OK, [OFV_IMG]=YAP_OK, [OFV_AUDIO]=YAP_OK,
        [OFV_VIDEO]=YAP_OK, [OFV_STREAMED_AUDIO]=YAP_OK, [OFV_STREAMED_VIDEO]=YAP_OK,
        [OFV_3DOBJ]=YAP_OK, [OFV_XR]=YAP_OK, [OFV_CANVAS_ANIM_REPLAY]=YAP_OK,
        [OFV_RAW]=YAP_OK, [OFV_RSHELL_SPECIAL]=YAP_OK,
    },
    [COMM_WIFI_AP] = {
        [OFV_TXT]=YAP_OK, [OFV_WEBPAGE]=YAP_OK, [OFV_IMG]=YAP_OK, [OFV_AUDIO]=YAP_OK,
        [OFV_VIDEO]=YAP_OK, [OFV_STREAMED_AUDIO]=YAP_OK, [OFV_STREAMED_VIDEO]=YAP_OK,
        [OFV_3DOBJ]=YAP_OK, [OFV_XR]=YAP_OK, [OFV_CANVAS_ANIM_REPLAY]=YAP_OK,
        [OFV_RAW]=YAP_OK, [OFV_RSHELL_SPECIAL]=YAP_OK,
    },
    [COMM_ESPNOW] = {
        [OFV_TXT]=YAP_OK, [OFV_IMG]=YAP_OK, [OFV_AUDIO]=YAP_OVERRIDE,
        [OFV_STREAMED_AUDIO]=YAP_OVERRIDE, //low bitrate voice maybe
        [OFV_CANVAS_ANIM_REPLAY]=YAP_OK, [OFV_RAW]=YAP_OK, [OFV_RSHELL_SPECIAL]=YAP_OK,
        [OFV_VIDEO]=YAP_OVERRIDE, [OFV_3DOBJ]=YAP_OVERRIDE,
    },
    [COMM_BLE] = {
        [OFV_TXT]=YAP_OK, [OFV_WEBPAGE]=YAP_OK, [OFV_IMG]=YAP_OK, [OFV_AUDIO]=YAP_OVERRIDE,
        [OFV_STREAMED_AUDIO]=YAP_OVERRIDE, [OFV_CANVAS_ANIM_REPLAY]=YAP_OK,
        [OFV_RAW]=YAP_OK, [OFV_RSHELL_SPECIAL]=YAP_OK, [OFV_3DOBJ]=YAP_OVERRIDE,
        [OFV_VIDEO]=YAP_OVERRIDE,
    },
    [COMM_BLE_MESH] = {
        [OFV_TXT]=YAP_OK, [OFV_RSHELL_SPECIAL]=YAP_OK,
        [OFV_RAW]=YAP_OVERRIDE, [OFV_IMG]=YAP_OVERRIDE, [OFV_CANVAS_ANIM_REPLAY]=YAP_OVERRIDE,
    },
    [COMM_LORA] = {
        [OFV_TXT]=YAP_OK, [OFV_RSHELL_SPECIAL]=YAP_OK,
        [OFV_RAW]=YAP_OVERRIDE, [OFV_IMG]=YAP_OVERRIDE, //it'll take forever
        [OFV_CANVAS_ANIM_REPLAY]=YAP_OVERRIDE, //shapes are tiny, actually not awful
    },
    [COMM_NFC] = {
        [OFV_TXT]=YAP_OK, [OFV_RAW]=YAP_OK, //nfcd lives here
        [OFV_RSHELL_SPECIAL]=YAP_OK, [OFV_WEBPAGE]=YAP_OK, //url records
    },
    [COMM_IR] = {
        [OFV_TXT]=YAP_OVERRIDE, [OFV_RAW]=YAP_OK, //raw = remote codes
    },
    [COMM_SUBG] = {
        [OFV_TXT]=YAP_OK, [OFV_RAW]=YAP_OK, [OFV_RSHELL_SPECIAL]=YAP_OK,
        [OFV_IMG]=YAP_OVERRIDE, [OFV_CANVAS_ANIM_REPLAY]=YAP_OVERRIDE,
    },
    [COMM_USB_SERIAL] = {
        [OFV_TXT]=YAP_OK, [OFV_WEBPAGE]=YAP_OK, [OFV_IMG]=YAP_OK, [OFV_AUDIO]=YAP_OK,
        [OFV_VIDEO]=YAP_OK, [OFV_3DOBJ]=YAP_OK, [OFV_CANVAS_ANIM_REPLAY]=YAP_OK,
        [OFV_RAW]=YAP_OK, [OFV_RSHELL_SPECIAL]=YAP_OK,
    },
    [COMM_USB_HID] = {
        [OFV_TXT]=YAP_OK, //types it as keystrokes
        [OFV_RSHELL_SPECIAL]=YAP_OK, //.duck scripts
    },
    [COMM_USB_MSC] = {
        //it's a drive, everything is a file
        [OFV_TXT]=YAP_OK, [OFV_WEBPAGE]=YAP_OK, [OFV_IMG]=YAP_OK, [OFV_AUDIO]=YAP_OK,
        [OFV_VIDEO]=YAP_OK, [OFV_3DOBJ]=YAP_OK, [OFV_XR]=YAP_OK,
        [OFV_CANVAS_ANIM_REPLAY]=YAP_OK, [OFV_RAW]=YAP_OK, [OFV_RSHELL_SPECIAL]=YAP_OK,
    },
    [COMM_UART_COLLECTIVE] = {
        [OFV_TXT]=YAP_OK, [OFV_IMG]=YAP_OK, [OFV_AUDIO]=YAP_OK, [OFV_RAW]=YAP_OK,
        [OFV_RSHELL_SPECIAL]=YAP_OK, [OFV_CANVAS_ANIM_REPLAY]=YAP_OK,
        [OFV_VIDEO]=YAP_OVERRIDE, [OFV_3DOBJ]=YAP_OVERRIDE,
    },
    [COMM_POGO] = {
        [OFV_RAW]=YAP_OK, [OFV_TXT]=YAP_OVERRIDE, //TBD until pogo protocol exists
    },
};