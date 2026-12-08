#pragma once
/* ST7789V2 command bytes (Sitronix ST7789V2 datasheet, section 9). */
#define ST7789V2_SWRESET   0x01
#define ST7789V2_SLPOUT    0x11
#define ST7789V2_INVON     0x21
#define ST7789V2_DISPON    0x29
#define ST7789V2_CASET     0x2A
#define ST7789V2_RASET     0x2B
#define ST7789V2_RAMWR     0x2C
#define ST7789V2_TEON      0x35   /* tearing effect line on (no TE pin on this board) */
#define ST7789V2_MADCTL    0x36
#define ST7789V2_COLMOD    0x3A
#define ST7789V2_RAMCTRL   0xB0
#define ST7789V2_PORCTRL   0xB2
#define ST7789V2_GCTRL     0xB7
#define ST7789V2_VCOMS     0xBB
#define ST7789V2_LCMCTRL   0xC0
#define ST7789V2_VDVVRHEN  0xC2
#define ST7789V2_VRHS      0xC3
#define ST7789V2_VDVS      0xC4
#define ST7789V2_FRCTRL2   0xC6
#define ST7789V2_PWCTRL1   0xD0
#define ST7789V2_PVGAMCTRL 0xE0
#define ST7789V2_NVGAMCTRL 0xE1

/* COLMOD parameter: 65K color interface, 16 bit/pixel. */
#define ST7789V2_COLMOD_RGB565 0x55
/* RAMCTRL parameter 1: RAM access from MCU interface (reset value). */
#define ST7789V2_RAMCTRL_P1_MCU 0x00
/* RAMCTRL parameter 2 reset value 0xF0: EPF=11, ENDIAN (D3)=0 (MSB first). */
#define ST7789V2_RAMCTRL_P2_BASE 0xF0
#define ST7789V2_RAMCTRL_P2_LITTLE_ENDIAN 0x08
