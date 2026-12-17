#ifndef GMU_UI_DOCK_H
#define GMU_UI_DOCK_H

#include <stdint.h>

#define DOCK_SLOT_COUNT 7

typedef struct {
    uint32_t id;
    const char *name;
    const char *shortcut;
    const char *desc;
    const uint16_t *icon;
} dock_item_t;

void dock_init(void);
void dock_draw(void);
void dock_select_next(void);
void dock_select_prev(void);
void dock_set_selected(int idx);
int  dock_get_selected(void);
const dock_item_t *dock_get_item(int idx);

#endif /* GMU_UI_DOCK_H */
