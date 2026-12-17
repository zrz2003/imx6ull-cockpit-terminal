/* Resource root paths for simulator and target board. */
#ifndef _RES_CONF_H_
#define _RES_CONF_H_

#ifdef SIMULATOR_LINUX
    #define FONT_PATH "./build/app/res/font/"
    #define IMAGE_PATH "./build/app/res/image/"
    #define SAVE_PATH "./build/app/res/"
    #define MUSIC_PATH "./build/app/res/music/"
#else
    #define FONT_PATH "/usr/res/font/"
    #define IMAGE_PATH "/usr/res/image/"
    #define SAVE_PATH "/usr/res/"
    #define MUSIC_PATH "/usr/res/music/"
#endif

#endif
