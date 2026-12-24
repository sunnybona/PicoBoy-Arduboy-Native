// pb_common.h — 启动器与各游戏固件共用的一段板级初始化 / 存档 / 槽位跳转
#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- flash 槽位布局（16MB flash） ----
 * 0x10000000  launcher（本固件，留 256KB）
 * 0x10040000 + i*0x80000  第 i 个游戏镜像（512KB/槽，最多 15 槽）
 * 每个游戏自己的存档 = 槽位末尾 4KB 扇区（slot + 0x7F000）
 */
#define PB_SLOT_BASE     0x10040000u
#define PB_SLOT_SIZE     0x00080000u
#define PB_SLOT_COUNT    15
#define PB_SLOT_ADDR(i)  (PB_SLOT_BASE + (uint32_t)(i) * PB_SLOT_SIZE)
#define PB_SLOT_SAVE_OFF 0x0007F000u   /* 存档扇区在槽内的偏移 */
#define PB_EEPROM_SIZE   1024

/* 系统主频：游戏/启动器统一 280MHz（真机已验证） */
#define PB_CLK_KHZ       133000u   /* 先跑标准 133MHz，确认 XIP 稳定后再考虑超频 */
#define PB_CLK_SAFE_KHZ  125000u

/* 板级全套初始化：vreg -> 280MHz -> flash 分频 -> stdio -> 按键 -> 显示 -> 音频 */
void pb_init_all(void);

/* 改主频并重算 flash(SSI) 分频 */
void pb_set_clk(uint32_t khz);

/* 存档：RAM 影子 + 槽位末尾扇区，脏了才写 */
void pb_eeprom_load(uint32_t slot_index);
void pb_eeprom_flush_if_dirty(void);   /* 需要时自己会降频写 flash 再升回来 */
void pb_eeprom_mark_dirty(void);

/* 跳转到槽位里的游戏镜像（成功则不再返回） */
void pb_jump_to_slot(uint32_t slot_index);

/* 槽位里是否有有效镜像（看向量表：SP 在 RAM 内、复位向量落在槽内且为奇数=Thumb） */
bool pb_slot_valid(uint32_t slot_index);

/* 回到启动器：整机复位（bootrom 从 0x10000000 重新跑） */
void pb_reboot_to_launcher(void) __attribute__((noreturn));

/* 进 USB BOOTSEL */
void pb_enter_bootsel(void) __attribute__((noreturn));

/* 串口（USB CDC）轮询：'Z'/'z' 进 BOOTSEL；返回读到的字符，无则 -1 */
int pb_console_poll(void);

#ifdef __cplusplus
}
#endif
