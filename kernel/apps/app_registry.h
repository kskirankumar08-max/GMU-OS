#ifndef GMU_APP_REGISTRY_H
#define GMU_APP_REGISTRY_H

#include <stdint.h>
#include "include/bootinfo.h"

#define APP_COUNT 7

#define APP_ID_TERMINAL 0
#define APP_ID_GMUINFO  1
#define APP_ID_FILEMGR  2
#define APP_ID_MONITOR  3
#define APP_ID_PONG     4
#define APP_ID_EDITOR   5
#define APP_ID_REBOOT   6

typedef struct {
    uint32_t id;
    const char *name;
    const char *title;
    void (*launch)(const gmu_boot_info_t *boot_info);
    int (*step)(uint8_t scancode, char ch);
    void (*close)(void);
} gmu_app_t;

void app_registry_init(void);
void app_launch(int app_id, const gmu_boot_info_t *boot_info);
int  app_step(uint8_t scancode, char ch);
int  app_is_running(void);
int  app_get_current_id(void);
void app_close(void);

#endif /* GMU_APP_REGISTRY_H */
