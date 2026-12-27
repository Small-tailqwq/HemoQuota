#ifndef HQ_WINDOW_PLACEMENT_H
#define HQ_WINDOW_PLACEMENT_H

#include <windows.h>
#include <stdint.h>

void hq_init_placement(const uint8_t *dir, size_t len);
int hq_prepare_window(HWND hwnd, int show);
void hq_attach_unmanaged_windows(LONG menu_state);

#endif
