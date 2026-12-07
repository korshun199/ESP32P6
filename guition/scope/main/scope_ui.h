#pragma once
#include "lvgl.h"
void scope_ui_create(lv_display_t *disp);

#ifdef SCOPE_PREVIEW
unsigned scope_ui_preview_requests(void);
void scope_ui_preview_logic(const uint8_t *bytes, unsigned count);
#endif
