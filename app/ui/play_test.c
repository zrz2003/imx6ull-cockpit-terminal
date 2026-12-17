/* Simple local audio playback via aplay. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

int test_play_audio(const char *url) {
    char cmd[200];
    memset(cmd, 0, sizeof(cmd));

    snprintf(cmd, sizeof(cmd), "aplay %s", url);

    int ret = system(cmd);

    printf("Play command: %s, system ret: %d\n", cmd, ret);
    return 0;
}
