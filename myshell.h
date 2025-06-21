#ifndef MYSHELL_H
#define MYSHELL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <dirent.h>
#include <ctype.h>

// Buffer and argument limits
#define BUFFER_SIZE 1024
#define ARG_LIMIT 64
#define TOKEN_DELIMS " \t\n"
#define MAX_IO_FILES 10
#define PATH_LIMIT 256

// Color codes for prompt and messages (changed from original)
#define COLOR_GREEN_BOLD   "\033[1;32m"
#define COLOR_MAGENTA_BOLD "\033[1;35m"
#define COLOR_CYAN         "\033[0;36m"
#define COLOR_RESET        "\033[0m"

// Structure for I/O redirection
typedef struct {
    char *file;
    char mode[3];   // "r", "w", "a"
    char symbol[3]; // ">", ">>", "<"
} IO_Redirect;

extern int errno;
extern char **environ;

// Function declarations
int run_command(char *input_line);
int execute_internal(char **argv, const IO_Redirect *input, const IO_Redirect *output, int *flags);
int print_error(int code, char **argv, const IO_Redirect *redir, const int *flags, char *msg);
int parse_command(char *input, char **argv, int *flags, IO_Redirect *input_files, IO_Redirect *output_files);
int builtin_cd(char **argv, const IO_Redirect *input, int *flags);
void builtin_clear(void);
int builtin_dir(char **argv, const IO_Redirect *input, int *flags);
int builtin_echo(char **argv, const IO_Redirect *input, int *flags);
int builtin_cat(char **argv, const IO_Redirect *input, int *flags);
int show_env(void);
int print_cwd(void);
int shell_loop(FILE *input_stream, const IO_Redirect *output, const int *flags);
void delay_loop(int n);
void resolve_path(char *abs_path, const char *rel_path);
int builtin_help(char **argv, const IO_Redirect *output, int *flags);
int run_batch(char **argv, const IO_Redirect *input, const IO_Redirect *output, int *flags);

#endif // MYSHELL_H 