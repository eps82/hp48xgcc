/* Modernized portable getpwd() for GCC 2.7.2 (Windows MSVC & POSIX). */

#include "config.h"

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <direct.h>
#define HP48_GETCWD _getcwd
#else
#include <unistd.h>
#define HP48_GETCWD getcwd
#endif

char *getpwd(void) {
    static char *pwd = NULL;
    if (pwd == NULL) {
        char buf[4096];
        if (HP48_GETCWD(buf, (int)sizeof(buf)) != NULL) {
            size_t len = strlen(buf);
            pwd = (char *)malloc(len + 1);
            if (pwd != NULL) {
                memcpy(pwd, buf, len + 1);
            }
        }
    }
    return pwd;
}
