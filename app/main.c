/* app main entry: LVGL init, display/input setup and main loop. */
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <signal.h>
#include "lvgl.h"
#include "page_conf.h"
#include "font_conf.h"
#include "music_conf.h"
#include "http_manager.h"

#include "osal_thread.h"
#include "audio_player_async.h"

extern void lv_port_disp_init(bool is_disp_orientation);
extern void lv_port_indev_init(void);

int main() {

#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);
#endif

    lv_init();

    lv_port_disp_init(true);

    lv_port_indev_init();

    font_init();

    http_request_create();

    init_page_main();

    while (1) {

        lv_task_handler();

        usleep(1000);
    }
    return 0;
}
