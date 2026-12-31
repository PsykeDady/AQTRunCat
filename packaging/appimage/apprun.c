#define _GNU_SOURCE
#include <libgen.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
/* AppRun: a program, not a script, so it needs no shell on the host. */
int main(int argc, char **argv)
{
    char self[PATH_MAX], path[PATH_MAX + 64];
    ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    if (n < 0) { perror("AppRun"); return 1; }
    self[n] = 0;
    snprintf(path, sizeof path, "%s/usr/bin/aqtruncat", dirname(self));
    argv[0] = path;
    execv(path, argv);
    perror(path);
    return 1;
}
