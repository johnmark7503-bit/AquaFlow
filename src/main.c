#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static void enable_debug_console(int *argc, char ***argv) {
    int requested = 0;
    const char *debug_env = getenv("AQUAFLOW_DEBUG");
    if (debug_env && *debug_env && strcmp(debug_env, "0") != 0 &&
        strcmp(debug_env, "false") != 0 &&
        strcmp(debug_env, "FALSE") != 0)
        requested = 1;

    int write_index = 1;
    for (int read_index = 1; read_index < *argc; ++read_index) {
        if (strcmp((*argv)[read_index], "--console") == 0) {
            requested = 1;
        } else {
            (*argv)[write_index++] = (*argv)[read_index];
        }
    }
    (*argv)[write_index] = NULL;
    *argc = write_index;
    if (!requested) return;

    if (!GetConsoleWindow() && !AllocConsole()) return;
    freopen("CONOUT$", "w", stdout);
    freopen("CONOUT$", "w", stderr);
    freopen("CONIN$", "r", stdin);
}

int main(int argc, char **argv) {
    enable_debug_console(&argc, &argv);
    return aquaflow_run(argc, argv);
}
