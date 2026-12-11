#include "myshell.h"

// Main entry point for the custom shell
int main(int argc, char *argv[]) {
    char input_buffer[BUFFER_SIZE];
    char shell_dir[PATH_LIMIT];
    char shell_env[PATH_LIMIT + 16] = "shell_path=";
    char manual_env[PATH_LIMIT + 48] = "manual_path=";
    char manual_file[PATH_LIMIT + 32];
    char path_env[BUFFER_SIZE * 2];
    int path_len;
    ssize_t exe_len;

    // Prepare PATH to include current shell directory
    strcpy(path_env, getenv("PATH"));
    strcat(path_env, ":");

    // Determine the directory where the shell is running.
    // /proc/self/exe names the real binary even when it was found through
    // PATH; the argv[0] logic below is kept as a fallback.
    exe_len = readlink("/proc/self/exe", shell_dir, PATH_LIMIT - 1);
    if (exe_len > 0 && exe_len < PATH_LIMIT - 1) {
        shell_dir[exe_len] = '\0';
        *strrchr(shell_dir, '/') = '\0';
    } else if (strcmp(argv[0], "./myshell") && strcmp(argv[0], "myshell")) {
        path_len = strlen(argv[0]);
        while (path_len && argv[0][path_len] != '/') path_len--;
        argv[0][path_len] = '\0';
        strcpy(shell_dir, argv[0]);
        resolve_path(shell_dir, argv[0]);
    } else {
        strcpy(shell_dir, getenv("PWD"));
    }

    strcat(path_env, shell_dir);
    setenv("PATH", path_env, 1);

    strcat(shell_env, shell_dir);
    strcat(shell_env, "/myshell");
    putenv(shell_env);

    // A source tree keeps readme next to the binary. An installed copy keeps
    // it in <prefix>/share/myshell; the path is relative to the binary so it
    // works for /usr, /usr/local and inside a snap.
    snprintf(manual_file, sizeof manual_file, "%s/readme", shell_dir);
    if (access(manual_file, R_OK) != 0)
        snprintf(manual_file, sizeof manual_file, "%s/../share/myshell/readme", shell_dir);
    strcat(manual_env, manual_file);
    putenv(manual_env);

    // If a batch file is provided as argument, execute it
    if (argc > 1) {
        strcpy(input_buffer, "myshell ");
        for (int i = 1; i < argc; i++) {
            strcat(input_buffer, argv[i]);
            strcat(input_buffer, " ");
        }
        run_command(input_buffer);
    } else {
        // Interactive mode
        builtin_clear();
        fprintf(stderr, COLOR_CYAN "Welcome to the custom shell!\n" COLOR_RESET);
        fprintf(stderr, COLOR_CYAN "Created by: Basem Daqarem, Ahmed Kalloub, Abed AlHameed Mieqati\n" COLOR_RESET);
        printf("Type " COLOR_MAGENTA_BOLD "help" COLOR_RESET " for manual.\n");
        printf("Type " COLOR_GREEN_BOLD "exit" COLOR_RESET " to quit.\n");
        shell_loop(stdin, NULL, NULL);
    }
    return 0;
} 