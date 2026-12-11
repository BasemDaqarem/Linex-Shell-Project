#include "myshell.h"
#include <fcntl.h>
#include <termios.h>

// Color codes for prompt and messages (customized for this shell)
#define COLOR_PROMPT      "\033[1;35m"   // Magenta for user prompt
#define COLOR_PATH        "\033[1;32m"   // Green for path
#define COLOR_INFO        "\033[1;36m"   // Cyan for info
#define COLOR_ERROR       "\033[1;31m"   // Red for errors
#define COLOR_RESET       "\033[0m"      // Reset to default

// Global state variables for batch/background execution
int batch_active = 0;         // Indicates if a batch file is being processed
int background_batch = 0;     // Indicates if a process is both background and batch
int output_count = 0;         // Number of output files for redirection
char batch_file[PATH_LIMIT];  // Name of the current batch file
int batch_line = 0;           // Line number in the batch file
int is_batch = 0;             // 1 if currently in batch mode, 0 otherwise
int char_index;               // Used for parsing
char *redir_token;            // Stores the current redirection token

/***********************************************************************
 * Function: run_command
 * ---------------------
 * Parses and executes a command line. Handles background execution,
 * built-in commands, and external commands.
 *
 * input_line: The command line to execute.
 *
 * returns: 0 on success, -1 on error, 1 if shell should exit.
 ***********************************************************************/
int run_command(char *input_line) {
    pid_t pid; // Process ID for forked processes
    char *argv[ARG_LIMIT]; // Argument vector for command
    int error; // Error code
    int flags[5]; // Flags for command state (background, redirection, etc.)
    IO_Redirect input_files[MAX_IO_FILES]; // Input redirection files
    IO_Redirect output_files[MAX_IO_FILES]; // Output redirection files

    // Parse the command line into arguments and redirection info
    error = parse_command(input_line, argv, flags, input_files, output_files);
    if (error) return -1; // If parsing failed, return error

    if (argv[0] == NULL) { // No command, just redirection
        for (int i = 0; i < flags[2]; i++) {
            char abs_path[PATH_LIMIT];
            int out_fd;
            resolve_path(abs_path, output_files[i].file);
            out_fd = open(abs_path,
                          (!strcmp(output_files[i].mode, "a") ? O_WRONLY | O_CREAT | O_APPEND : O_WRONLY | O_CREAT | O_TRUNC),
                          0644);
            if (out_fd >= 0) close(out_fd); // Just create/truncate the file, then close
        }
        output_count = 0;
        flags[2] = 0; // Reset output redirection flag
        return 0;
    }

    // Handle the 'quit' or 'exit' command
    if (!strcmp(argv[0], "quit") || !strcmp(argv[0], "exit")) {
        if (argv[1]) print_error(-2, argv + 1, NULL, NULL, argv[0]); // No arguments allowed after quit/exit
        if (output_count > 1) { // If multiple output files, just print exit
            fprintf(stderr, "Exit\n");
            return 1;
        }
        if (is_batch)
            fprintf(stderr, "Batch file \"%s\" is finished!\n", batch_file);
        else
            fprintf(stderr, "\n\t\tGoodbye! \n\n");
        exit(0); // Terminate the shell
    }

    // Handle background execution (if '&' is present)
    if (flags[0]) {
        switch (pid = fork()) {
            case -1:
                print_error(-9, NULL, NULL, flags, "fork"); // Fork failed
            case 0:
                delay_loop(12); // Delay to ensure order of processes
                fprintf(stderr, "\n");
                execute_internal(argv, input_files, output_files, flags); // Execute the command in child
                exit(1);
            default:
                if (is_batch == 0)
                    fprintf(stderr, "pid=%d\n", pid); // Print child PID in parent
        }
    } else {
        // Foreground execution
        execute_internal(argv, input_files, output_files, flags);
    }
    return 0;
}

/***********************************************************************
 * Function: execute_internal
 * --------------------------
 * Executes a parsed command, handling built-in and external commands,
 * as well as input/output redirection.
 *
 * argv: Argument vector for the command
 * input: Input redirection info
 * output: Output redirection info
 * flags: Command state flags
 *
 * returns: 0 on success, -1 or error code on failure
 ***********************************************************************/

int execute_internal(char **argv, const IO_Redirect *input, const IO_Redirect *output, int *flags) { // Start of function definition
    char abs_path[PATH_LIMIT], parent_env[PATH_LIMIT]; // Buffers for absolute path and parent environment variable
    FILE *inf = NULL; // File pointer for input redirection
    pid_t child_pid; // Variable to store child process ID
    int stdout_copy = -1; // Variable to store original stdout file descriptor
    int out_fd; // Variable to store output file descriptor
    int builtin_result = 0; // Store result of built-in command
    int is_builtin = 0; // Flag to indicate if a built-in was executed

    // التعامل مع إعادة التوجيه للإخراج (stdout)
    if (flags[2]) { // If there is output redirection
        resolve_path(abs_path, output->file); // Get the absolute path for the output file
        out_fd = open(abs_path, // Open the output file
                      (!strcmp(output->mode, "a") ? O_WRONLY | O_CREAT | O_APPEND : O_WRONLY | O_CREAT | O_TRUNC), // Use append or write mode
                      0644); // Set file permissions
        if (out_fd < 0) { // If opening the file failed
            print_error(-6, NULL, NULL, NULL, output->file); // Print error message
            if (flags[0]) exit(1); // If background, exit child
            else return -4; // Otherwise, return error
        }

        stdout_copy = dup(STDOUT_FILENO);       // Duplicate stdout so it can be restored later
        dup2(out_fd, STDOUT_FILENO);            // Redirect stdout to the output file
        close(out_fd);                          // Close the file descriptor (stdout now points to file)
    }

    // أوامر داخلية
    if (!strcmp(argv[0], "cd")) {
        builtin_result = builtin_cd(argv, input, flags);
        is_builtin = 1;
    } else if (!strcmp(argv[0], "clr") || !strcmp(argv[0], "clear")) {
        if (output_count == 0) builtin_clear();
        if (argv[1] || flags[1] || flags[2]) print_error(4, NULL, NULL, NULL, argv[0]);
        is_builtin = 1;
    } else if (!strcmp(argv[0], "dir")) {
        builtin_result = builtin_dir(argv, input, flags);
        is_builtin = 1;
    } else if (!strcmp(argv[0], "echo")) {
        builtin_result = builtin_echo(argv, input, flags);
        is_builtin = 1;
    } else if (!strcmp(argv[0], "environ")) {
        show_env();
        if (flags[1]) print_error(-3, NULL, input, flags, "environ");
        if (argv[1]) print_error(-2, argv + 1, NULL, NULL, "environ");
        is_builtin = 1;
    } else if (!strcmp(argv[0], "help") || !strcmp(argv[0], "?")) {
        builtin_help(argv, output, flags);
        if (flags[1]) print_error(-3, NULL, input, flags, argv[0]);
        is_builtin = 1;
    } else if (!strcmp(argv[0], "pause")) {
        // Check if 'pause' command has any arguments or redirection flags (input/output/appending)
        if (argv[1] || flags[1] || flags[2]) print_error(4, NULL, NULL, NULL, argv[0]);
        // Only execute pause if not in background or batch mode
        if (flags[0] + background_batch == 0) {
            // Prompt the user to press Enter to continue
            printf("Please press <Enter> to continue...");
            fflush(stdout); // Ensure the prompt is displayed immediately
            struct termios oldt, newt; // Structures to hold terminal settings
            tcgetattr(STDIN_FILENO, &oldt); // Get current terminal settings
            newt = oldt; // Copy current settings to modify
            newt.c_lflag &= ~(ICANON | ECHO); // Disable canonical mode and echo (no line buffering, no input echo)
            tcsetattr(STDIN_FILENO, TCSANOW, &newt); // Apply new settings immediately
            int c;
            // Wait for the user to press Enter (either '\n' or '\r')
            while ((c = getchar()) != '\n' && c != '\r');
            tcsetattr(STDIN_FILENO, TCSANOW, &oldt); // Restore original terminal settings
            printf("\n"); // Print a newline after resuming
        }
        is_builtin = 1; // Mark as a built-in command
    } else if (!strcmp(argv[0], "pwd")) {
        print_cwd();
        if (flags[1]) print_error(-3, NULL, input, flags, "pwd");
        if (argv[1]) print_error(-2, argv + 1, NULL, NULL, "pwd");
        is_builtin = 1;
    } else if (!strcmp(argv[0], "myshell") || !strcmp(argv[0], "shell")) {
        builtin_result = run_batch(argv, input, output, flags);
        is_builtin = 1;
    } else if (!strcmp(argv[0], "cat")) {
        builtin_result = builtin_cat(argv, input, flags);
        is_builtin = 1;
    }

    if (!is_builtin) {
        // أوامر خارجية
        strcpy(parent_env, "parent="); // Prepare the parent environment variable string
        strcat(parent_env, getenv("shell_path")); // Append the shell path to the parent environment variable
        switch (child_pid = fork()) { // Fork a new process and store the PID
            case -1: // If fork failed
                print_error(-9, NULL, NULL, NULL, "fork"); // Print error message for fork failure
            case 0: // Child process
                if (flags[1]) { // If input redirection is specified
                    resolve_path(abs_path, input->file); // Get the absolute path for the input file
                    inf = freopen(abs_path, "r", stdin); // Redirect stdin to the input file
                    if (!inf) { // If opening the input file failed
                        print_error(-6, NULL, NULL, NULL, input->file); // Print error message
                        exit(1); // Exit the child process
                    }
                }
                putenv(parent_env); // Set the parent environment variable for the child
                execvp(argv[0], argv); // Execute the external command
                print_error(-1, argv, NULL, NULL, NULL); // Print error if exec fails
                if (inf) fclose(inf); // Close the input file if it was opened
                exit(0); // Exit the child process
            default: // Parent process
                if (flags[0] == 0) // If not a background process
                    waitpid(child_pid, NULL, WUNTRACED); // Wait for the child process to finish
        }
    }

    // استعادة stdout بعد التوجيه (Restore stdout after redirection)
    if (flags[2] && stdout_copy != -1) { // If output was redirected and we have a saved stdout
        fflush(stdout); // Flush the output buffer
        dup2(stdout_copy, STDOUT_FILENO); // Restore the original stdout
        close(stdout_copy); // Close the saved file descriptor
    }

    if (flags[2] > 1) { // If there are more output files to handle
        int n = flags[2]; // Store the number of output files
        for (int i = 1; i < n; i++) { // Loop through each additional output file
            int temp_stdout = dup(STDOUT_FILENO); // Save the current stdout
            char abs_path2[PATH_LIMIT]; // Buffer for the absolute path of the output file
            int out_fd2; // File descriptor for the output file
            resolve_path(abs_path2, (output + i)->file); // Get the absolute path for the output file
            out_fd2 = open(abs_path2,
                          (!strcmp((output + i)->mode, "a") ? O_WRONLY | O_CREAT | O_APPEND : O_WRONLY | O_CREAT | O_TRUNC),
                          0644); // Open the output file with the correct mode
            if (out_fd2 < 0) { // If opening the file failed
                print_error(-6, NULL, NULL, NULL, (output + i)->file); // Print error message
                continue; // Skip to the next output file
            }
            dup2(out_fd2, STDOUT_FILENO); // Redirect stdout to the new output file
            close(out_fd2); // Close the file descriptor

            // Execute the command for this output file
            execute_internal(argv, input, output + i, flags); // Recursively call execute_internal for the next output file

            // Restore stdout
            fflush(stdout); // Flush the output buffer
            dup2(temp_stdout, STDOUT_FILENO); // Restore the saved stdout
            close(temp_stdout); // Close the saved file descriptor
        }
    }

    // Restore stdout for the first output file (or if only one)
    if (stdout_copy != -1) { // If we saved the original stdout
        fflush(stdout); // Flush the output buffer
        dup2(stdout_copy, STDOUT_FILENO); // Restore the original stdout
        close(stdout_copy); // Close the saved file descriptor
    }

    if (flags[0]) exit(0); // If this is a background process, exit
    if (is_builtin)
        return builtin_result;
    return 0; // Return success
}
/***********************************************************************
 * Function: print_error
 * ---------------------
 * Prints error messages for various error codes and situations.
 *
 * code: Error code
 * argv: Argument vector (for unknown command)
 * redir: Redirection info (for redirection errors)
 * flags: Command state flags
 * msg: Additional message or info
 *
 * returns: 1 (always)
 ***********************************************************************/
int print_error(int code, char **argv, const IO_Redirect *redir, const int *flags, char *msg) { // Start of print_error function
    if (is_batch) // If currently in batch mode
        fprintf(stderr, "Line %d of batch '%s': ", batch_line, batch_file); // Print batch info before error message
    switch (code) { // Switch on the error code
        case 0:
            fprintf(stderr, "%s\n", msg); break; // Print a generic message
        case 1:
            fprintf(stderr, "Format Error: invalid argument '%s' for redirection\n", redir_token); break; // Invalid argument for redirection
        case 2:
            fprintf(stderr, "Format Error: '%s' followed by invalid argument '%c'\n", redir_token, *msg); break; // Redirection followed by invalid argument
        case 3:
            fprintf(stderr, "No help found for '%s'.\n", msg); break; // No help found for the given command
        case 4:
            fprintf(stderr, "No argument needed after '%s'.\n", msg); break; // No argument should follow this command
        case 5:
            fprintf(stderr, "Too many files for %s redirection.\n", msg); break; // Too many files for redirection
        case -1:
            fprintf(stderr, "unsupported command, please print help command for guide\n"); // Custom unsupported command message
            while (argv && *argv) fprintf(stderr, "%s ", *argv++); // Print the unknown command and its arguments
            fprintf(stderr, "\n");
            break;
        case -2:
            fprintf(stderr, "Invalid arguments after '%s'.\n", msg); break; // Invalid arguments after command
        case -3:
            fprintf(stderr, "Invalid input redirection after '%s'.\n", msg); break; // Invalid input redirection
        case -4:
            fprintf(stderr, "Invalid output redirection after '%s'.\n", msg); break; // Invalid output redirection
        case -5:
            fprintf(stderr, "Path Error: '%s' not found or not a directory.\n", msg); break; // Path not found or not a directory
        case -6:
            fprintf(stderr, "File Error: cannot open '%s'.\n", msg); break; // File cannot be opened
        case -7:
            fprintf(stderr, "Overflow: path too long (%d).\n", PATH_LIMIT); break; // Path too long
        default:
            fprintf(stderr, "%s: %s\n", strerror(errno), msg); break; // Print system error message
    }
    return 1; // Always return 1
}

/***********************************************************************
 * Function: parse_command
 * -----------------------
 * Parses a command line into arguments and redirection info.
 * Handles background execution, input/output redirection, and argument splitting.
 *
 * input: The command line to parse
 * argv: Argument vector to fill
 * flags: Command state flags
 * input_files: Array to store input redirection info
 * output_files: Array to store output redirection info
 *
 * returns: 0 on success, error code on failure
 ***********************************************************************/
int parse_command(char *input, char **argv, int *flags, IO_Redirect *input_files, IO_Redirect *output_files) { 
    int i, j, n, m, flag, argc, errortype; // Declare variables for parsing
    char c; // Character variable for scanning input
    flags[0] = flags[1] = flags[2] = flags[3] = flags[4] = 0; // Reset all flags to 0
    errortype = char_index = argc = 0; // Reset error type, char index, and argument count
    argv[0] = NULL; // Initialize argument vector
    redir_token = NULL; // Initialize redirection token
    flag = 1; // Used to track if we are in a new argument
    i = m = n = -1; // Initialize indices for scanning, input, and output files

    // Scan the command line character by character
    while (input[++i] && input[i] != '#') { // Loop through each character until end or comment
        c = input[i]; // Get current character
        switch (c) {
            case '<': // Input redirection
                char_index++; // Increment character index
                if (flag == 0) { flag = 1; input[i] = '\0'; } // End previous argument if needed
                redir_token = "<"; // Set redirection token
                while (input[++i] == ' ' || input[i] == '\t'); // Skip spaces
                if (input[i] < 32 || input[i] == '#') { // If end of line or comment
                    errortype = print_error(1, NULL, NULL, NULL, "<"); // Print error
                    break;
                } else if (input[i] == '&' || input[i] == '<' || input[i] == '>' || input[i] == '|' || input[i] == ';') { // Invalid after <
                    char_index++;
                    errortype = print_error(2, NULL, NULL, NULL, input + i); // Print error
                    break;
                }
                if (argc < 2) flags[4] = 1; // Input redirection before args
                m++; // Increment input file count
                i--; // Step back to process filename
                break;
            case '>': // Output redirection
                char_index++; // Increment character index
                if (flag == 0) { flag = 1; input[i] = '\0'; } // End previous argument if needed
                n++; // Increment output file count
                if (input[i + 1] == '>') { // Append mode
                    input[++i] = '\0'; // Null-terminate previous token
                    redir_token = ">>"; // Set redirection token to append
                } else redir_token = ">"; // Set redirection token to write
                while (input[++i] == ' ' || input[i] == '\t'); // Skip spaces
                if (input[i] < 32 || input[i] == '#') { // If end of line or comment
                    errortype = print_error(1, NULL, NULL, NULL, NULL); // Print error
                    break;
                } else if (input[i] == '&' || input[i] == '<' || input[i] == '>' || input[i] == '|' || input[i] == ';') { // Invalid after >
                    char_index++;
                    errortype = print_error(2, NULL, NULL, NULL, input + i); // Print error
                    break;
                }
                i--; // Step back to process filename
                break;
            case '&': // Background execution
                char_index++; // Increment character index
                if (flag == 0) { flag = 1; input[i] = '\0'; } // End previous argument if needed
                if (flags[0]) { // If background already set
                    errortype = print_error(0, NULL, NULL, NULL, "Format Error: argument '&' occurs more than once"); // Print error
                    break;
                }
                flags[0] = 1; // Set background flag
                break;
            case ' ':
            case '\t': // Whitespace
                if (flag == 0) { flag = 1; input[i] = '\0'; } // End previous argument if needed
                while (input[++i] == ' ' || input[i] == '\t'); // Skip additional spaces
                i--; // Step back to process next character
                break;
            case '\n':
            case '\r': // End of line
                input[i] = '\0'; // Null-terminate argument
                i--; // Step back to process next character
                break;
            default: // Regular argument or filename
                char_index++; // Increment character index
                if (flag) { // If starting a new argument or filename
                    flag = 0; // Mark as inside an argument
                    if (redir_token && m <= MAX_IO_FILES && n <= MAX_IO_FILES) { // If redirection token is set
                        if (m == MAX_IO_FILES) errortype = print_error(5, NULL, NULL, NULL, "input"); // Too many input files
                        else if (n == MAX_IO_FILES) errortype = print_error(5, NULL, NULL, NULL, "output"); // Too many output files
                        else if (!strcmp(redir_token, "<")) input_files[m].file = input + i; // Set input file
                        else if (!strcmp(redir_token, ">>")) { // Append output
                            strcpy(output_files[n].mode, "a"); // Set mode to append
                            strcpy(output_files[n].symbol, ">>"); // Set symbol to >>
                            output_files[n].file = input + i; // Set output file
                        } else if (!strcmp(redir_token, ">")) { // Write output
                            strcpy(output_files[n].mode, "w"); // Set mode to write
                            strcpy(output_files[n].symbol, ">"); // Set symbol to >
                            output_files[n].file = input + i; // Set output file
                        }
                        redir_token = NULL; // Clear redirection token
                    } else argv[argc++] = input + i; // Otherwise, add to argument vector
                }
                if (c == '\\' && input[i + 1] == ' ') { // Handle escaped space
                    input[i] = ' '; // Replace backslash with space
                    if (!isspace(input[i + 2])) { // If next character is not whitespace
                        j = i + 1; // Start shifting characters
                        while (input[++j]) input[j - 1] = input[j]; // Shift characters left
                    }
                }
        }
    }
    argv[argc] = NULL; // Null-terminate argument list
    flags[1] = m + 1; // Number of input files
    flags[2] = n + 1; // Number of output files
    flags[3] = argc;  // Argument count
    if (errortype || (argc == 0 && char_index)) print_error(0, NULL, NULL, NULL, "Warning: nothing will be executed"); // Print warning if nothing to execute
    return errortype; // Return error type (0 if no error)
}

/***********************************************************************
 * Function: builtin_cd
 * --------------------
 * Implements the 'cd' command to change the current directory.
 * Handles input redirection and updates the PWD environment variable.
 ***********************************************************************/
int builtin_cd(char **argv, const IO_Redirect *input, int *flags) { // Start of builtin_cd function
    char dir_path[PATH_LIMIT], abs_path[PATH_LIMIT], dir_name[PATH_LIMIT]; // Buffers for directory paths and names
    char *current_dir; // Pointer to hold the current directory string
    int i; // Loop variable
    FILE *inf; // File pointer for input redirection
    if (flags[4]) { // If input redirection before arguments
        if (argv[1]) print_error(-2, argv + 1, NULL, NULL, "cd"); // Error if extra arguments
        if (--flags[1]) print_error(-3, NULL, input + 1, flags, "cd"); // Error if more than one input file
        resolve_path(abs_path, input->file); // Get the absolute path for the input file
        inf = fopen(abs_path, "r"); // Open the input file
        if (!inf) { // If opening the file failed
            print_error(-6, NULL, NULL, flags, input->file); // Print error message
            return -2; // Return error
        }
        fgets(dir_name, PATH_LIMIT, inf); // Read the directory name from the file
        fclose(inf); // Close the input file
        argv[1] = strtok(dir_name, " \b\n\r"); // Tokenize the directory name and set as argument
        i = 2; // Start from the next argument
        while ((argv[i] = strtok(NULL, " \b\n\r"))); // Tokenize any additional arguments
    } else if (flags[1]) print_error(-3, NULL, input, flags, "cd"); // Error if input redirection after arguments
    if (argv[1]) { // If a directory argument is provided
        if (argv[2]) print_error(-2, argv + 2, NULL, NULL, "cd"); // Error if extra arguments
        resolve_path(dir_path, argv[1]); // Get the absolute path for the directory
    } else {
        fprintf(stdout, "%s\n", getenv("PWD")); // Print the current directory if no argument is given
        return 0; // Return success
    }
    if (chdir(dir_path)) { // Try to change the directory
        print_error(-5, NULL, NULL, flags, argv[1]); // Print error if chdir fails
        return -2; // Return error
    }
    current_dir = (char *)malloc(BUFFER_SIZE); // Allocate buffer for new PWD
    if (!current_dir) print_error(-9, NULL, NULL, flags, "malloc failed"); // Print error if malloc fails
    getcwd(current_dir, BUFFER_SIZE); // Get the new working directory
    setenv("PWD", current_dir, 1); // Update the PWD environment variable
    free(current_dir); // Free the allocated buffer
    return 0; // Return success
}

/***********************************************************************
 * Function: builtin_clear
 * -----------------------
 * Implements the 'clear' or 'clr' command to clear the terminal screen.
 ***********************************************************************/
void builtin_clear(void) {
    system("clear"); // Use system call to clear screen
}

/***********************************************************************
 * Function: builtin_dir
 * ---------------------
 * Implements the 'dir' command to list directory contents.
 * Handles input redirection and uses 'ls -al' for listing.
 ***********************************************************************/
int builtin_dir(char **argv, const IO_Redirect *input, int *flags) {
    FILE *inf;
    pid_t pid;
    DIR *d;
    int i;
    char abs_path[PATH_LIMIT], dir_path[PATH_LIMIT], dir_name[PATH_LIMIT];
    if (flags[4]) { // Input redirection before args
        if (argv[1]) print_error(-2, argv + 1, NULL, NULL, "dir");
        if (--flags[1]) print_error(-3, NULL, input, flags, "dir");
        resolve_path(abs_path, input->file);
        inf = fopen(abs_path, "r");
        if (!inf) {
            print_error(-6, NULL, NULL, flags, input->file);
            return -2;
        }
        fgets(dir_name, PATH_LIMIT, inf);
        fclose(inf);
        argv[1] = strtok(dir_name, " \b\n\r");
        i = 2;
        while ((argv[i] = strtok(NULL, " \b\n\r")));
    } else if (flags[1]) print_error(-3, NULL, input, flags, "dir");
    if (argv[1]) { // Directory argument provided
        if (argv[2]) print_error(-2, argv + 2, NULL, NULL, "dir");
        resolve_path(dir_path, argv[1]);
    } else strcpy(dir_path, "."); // Default to current directory
    d = opendir(dir_path); // Check if directory exists
    if (!d) {
        print_error(-5, NULL, NULL, flags, argv[1]);
        return -2;
    }
    closedir(d);
    switch (pid = fork()) { // Fork to run 'ls -al'
        case -1:
            print_error(-9, NULL, NULL, flags, "fork");
        case 0:
            execlp("ls", "ls", "-al", dir_path, NULL); // List directory
            print_error(-9, NULL, NULL, flags, "execlp");
            exit(1);
        default:
            waitpid(pid, NULL, WUNTRACED); // Wait for child
    }
    return 0;
}

/***********************************************************************
 * Function: builtin_echo
 * ----------------------
 * Implements the 'echo' command to print arguments or file contents.
 * Handles input redirection and multiple output files.
 ***********************************************************************/
int builtin_echo(char **argv, const IO_Redirect *input, int *flags) { // Start of the function to implement the 'echo' command
    FILE *inf; // File pointer for reading from input files if redirected
    char abs_path[PATH_LIMIT]; // Buffer to store the absolute path of input files
    char buf[BUFFER_SIZE]; // Buffer to store lines read from input files
    int j, k; // Loop variables

    if (flags[4]) { // If input redirection is specified before arguments
        if (argv[1]) print_error(-2, argv + 1, NULL, NULL, "echo"); // Print error if extra arguments are present
        for (j = 0; j < flags[1]; j++) { // Loop through all input files
            resolve_path(abs_path, input[j].file); // Convert the input file path to an absolute path
            inf = fopen(abs_path, "r"); // Open the input file for reading
            if (!inf) { // If opening the file failed
                print_error(-6, NULL, NULL, NULL, input[j].file); // Print error message for file open failure
                return -2; // Return error code
            }
            if (flags[2] == 0 && output_count == 0) // If not redirecting output, print info message
                fprintf(stderr, "The contents of file \"%s\" is:\n", input[j].file); // Print which file is being echoed
            while (!feof(inf)) { // While not at end of file
                if (fgets(buf, BUFFER_SIZE, inf)) // Read a line from the file
                    fprintf(stdout, "%s", buf); // Print the line to stdout
            }
            fclose(inf); // Close the input file
            fprintf(stdout, "\n"); // Print a newline after each file
        }
    } else { // If not using input redirection
        if (flags[1]) print_error(-3, NULL, input, flags, "echo"); // Print error if input redirection is after arguments
        if (argv[1]) { // If there are arguments to echo
            for (k = 1; k < flags[3] - 1; k++) // Loop through all arguments except the last
                fprintf(stdout, "%s ", argv[k]); // Print each argument followed by a space
            fprintf(stdout, "%s", argv[k]); // Print the last argument without a trailing space
        }
        fprintf(stdout, "\n"); // Print a newline at the end
    }
    return 0; // Return success
}

/***********************************************************************
 * Function: show_env
 * ------------------
 * Prints all environment variables to stdout.
 ***********************************************************************/
int show_env(void) { // Start of the function to print all environment variables
    char **env = environ; // Declare a pointer to the environment variable array
    while (*env) // Loop through all environment variables until a NULL pointer is found
        fprintf(stdout, "%s\n", *env++); // Print the current environment variable, then move to the next
    return 0; // Return success
}

/***********************************************************************
 * Function: print_cwd
 * -------------------
 * Prints the current working directory (PWD environment variable).
 ***********************************************************************/
int print_cwd(void) { // Start of the function to print the current working directory
    fprintf(stdout, "PWD = %s\n", getenv("PWD")); // Print the value of the PWD environment variable to stdout
    return 0; // Return success
}

/***********************************************************************
 * Function: shell_loop
 * --------------------
 * Main shell loop: prompts user, reads input, and executes commands.
 * Handles both interactive and batch modes.
 ***********************************************************************/
int shell_loop(FILE *input_stream, const IO_Redirect *output, const int *flags) { // Start of the main shell loop function
    char line[BUFFER_SIZE]; // Buffer to store each input line from the user or batch file
    int done = 0; // Flag to indicate if the shell should exit (1 means exit)

    do { // Start the main loop
        if (input_stream == stdin && !output) { // If running interactively (not in batch mode or with output redirection)
            // Print the shell prompt with the user and current directory, using color codes
            fprintf(stderr, COLOR_PROMPT "%s" COLOR_RESET ":" COLOR_PATH "%s" COLOR_RESET "$ ", getenv("USER"), getenv("PWD"));
            fflush(stderr); // Flush the prompt to ensure it appears immediately
        }
        if (fgets(line, BUFFER_SIZE, input_stream)) { // Read a line of input from the input stream
            done = run_command(line); // Parse and execute the command, store the result
            if (done == 1) break; // If the command signals exit (returns 1), break the loop
        }
    } while (!feof(input_stream)); // Continue looping until end of file is reached (for batch files)
    return 0; // Return success
}
/***********************************************************************
 * Function: delay_loop
 * --------------------
 * Simple delay loop for background jobs (to ensure process order).
 ***********************************************************************/
void delay_loop(int n) { // Start of the function to create a simple delay
    n = n * 1000000; // Scale the input value to create a longer delay (convert to microseconds)
    while (n--); // Busy-wait loop: decrement n until it reaches zero (does nothing but waste time)
}

/***********************************************************************
 * Function: resolve_path
 * ----------------------
 * Converts a relative or special path to an absolute path.
 * Handles ~, ., .., and relative paths.
 ***********************************************************************/
void resolve_path(char *abs_path, const char *rel_path) { // Start of the function to resolve a relative path to an absolute path
    int i = 0, j = 0; // Loop variables for indexing
    abs_path[0] = '\0'; // Clear the output buffer to start with an empty string
    char *old_dir, *current_dir; // Pointers for storing directory paths

    if (rel_path[0] == '~') { // If the path starts with '~' (home directory)
        strcpy(abs_path, getenv("HOME")); // Copy the HOME environment variable to abs_path
        j = strlen(abs_path); // Set j to the end of the string
        i = 1; // Skip the '~' character in rel_path
    } else if (rel_path[0] == '.' && rel_path[1] == '.') { // If the path starts with '..' (parent directory)
        old_dir = getenv("PWD"); // Save the current directory
        chdir(".."); // Change to the parent directory
        current_dir = (char *)malloc(BUFFER_SIZE); // Allocate buffer for the parent directory path
        if (!current_dir) print_error(-9, NULL, NULL, NULL, "malloc failed"); // Print error if malloc fails
        getcwd(current_dir, BUFFER_SIZE); // Get the current (parent) directory path
        strcpy(abs_path, current_dir); // Copy the parent directory path to abs_path
        j = strlen(abs_path); // Set j to the end of the string
        i = 2; // Skip the '..' in rel_path
        chdir(old_dir); // Restore the original directory
        free(current_dir); // Free the allocated buffer
    } else if (rel_path[0] == '.') { // If the path starts with '.' (current directory)
        strcpy(abs_path, getenv("PWD")); // Copy the current directory to abs_path
        j = strlen(abs_path); // Set j to the end of the string
        i = 1; // Skip the '.' in rel_path
    } else if (rel_path[0] != '/') { // If the path is a relative path (does not start with '/')
        strcpy(abs_path, getenv("PWD")); // Copy the current directory to abs_path
        strcat(abs_path, "/"); // Add a '/' to separate the directory and the file
        j = strlen(abs_path); // Set j to the end of the string
        i = 0; // Start from the beginning of rel_path
    }
    strcat(abs_path + j, rel_path + i); // Append the rest of rel_path to abs_path
    return; // End of function
}

/***********************************************************************
 * Function: builtin_help
 * ----------------------
 * Implements the 'help' command to display the user manual.
 * Searches for keywords and prints relevant sections from the manual file.
 ***********************************************************************/
int builtin_help(char **argv, const IO_Redirect *output, int *flags) { // Start of the function to implement the 'help' command
    FILE *manual; // File pointer for the manual/readme file
    char buffer[BUFFER_SIZE]; // Buffer to store lines read from the manual
    char keywords[BUFFER_SIZE] = "<help "; // Buffer to build the search keyword string, initialized with "<help "
    int i, len; // Loop variable and variable for keyword length

    // Build the keyword string for searching
    for (i = 1; argv[i]; i++) { // Loop through all arguments after 'help'
        strcat(keywords, argv[i]); // Append each argument to the keywords buffer
        strcat(keywords, " "); // Add a space after each argument
    }
    len = strlen(keywords); // Get the length of the keyword string
    keywords[len - 1] = '>'; // Replace the last space with '>' to complete the search tag
    keywords[len] = '\0'; // Null-terminate the string

    // If 'help more', show the whole manual
    if (!strcmp(keywords, "<help more>")) { // If the user requested the full manual
        strcpy(buffer, "more "); // Start building the command to show the manual with 'more'
        strcat(buffer, getenv("manual_path")); // Append the path to the manual file
        for (i = 0; i < flags[2]; i++) { // If there is output redirection, append the redirection symbols and files
            strcat(buffer, output[i].symbol); // Append the redirection symbol (e.g., > or >>)
            strcat(buffer, output[i].file); // Append the output file name
        }
        run_command(buffer); // Run the constructed command to show the manual
        return 0; // Return success
    }

    manual = fopen(getenv("manual_path"), "r"); // Open the manual file for reading
    if (!manual) { // Manual missing or unreadable: report it instead of crashing
        fprintf(stderr, "help: cannot open manual '%s': %s\n", getenv("manual_path"), strerror(errno));
        return -1;
    }

    // Search for the keyword section
    while (!feof(manual) && fgets(buffer, BUFFER_SIZE, manual)) { // Read each line until end of file or keyword found
        if (strstr(buffer, keywords)) break; // If the line contains the keyword, break the loop
    }

    // Print the section until '#' is found
    while (!feof(manual) && fgets(buffer, BUFFER_SIZE, manual)) { // Read and print lines until a section delimiter is found
        if (buffer[0] == '#') break; // Stop printing at the next section delimiter
        fputs(buffer, stdout); // Print the line to stdout
    }

    // If not found, print error
    if (feof(manual)) { // If the end of the file was reached without finding the section
        keywords[len - 1] = '\0'; // Remove the trailing '>' for the error message
        print_error(3, NULL, NULL, NULL, &keywords[6]); // Print error: no help found for the command
    }
    if (manual) fclose(manual); // Close the manual file if it was opened
    return 0; // Return success
}

/***********************************************************************
 * Function: run_batch
 * -------------------
 * Implements the 'myshell batchfile' command to execute commands from a file.
 * Handles input/output redirection and prevents infinite recursion.
 ***********************************************************************/
int run_batch(char **argv, const IO_Redirect *input, const IO_Redirect *output, int *flags) { // Start of the function to implement the 'myshell batchfile' command
    FILE *batch = NULL; // File pointer for the batch file
    char abs_path[PATH_LIMIT], prev_batch_path[PATH_LIMIT]; // Buffers for absolute paths
    int i = 0; // Loop variable
    pid_t pid; // Process ID for forked process

    if (is_batch) // If already in batch mode
        fprintf(stderr, "Line %d of batch '%s': ", batch_line, batch_file); // Print batch info

    if (flags[4]) { // If input redirection is specified before arguments
        if (argv[1]) fprintf(stderr, "Note: can not open more than one inputfile after commnad '%s'.\n", argv[0]); // Warn if extra arguments
        argv[1] = input->file; // Set the batch file argument from input redirection
        --flags[1]; // Decrement input file count
        i = 1; // Set index for input
    }

    if (argv[1]) { // If a batch file argument is provided
        if (flags[1] > 0) print_error(-3, NULL, input + i, flags, argv[0]); // Error if more than one input file
        if (argv[2]) print_error(-2, argv + 2, NULL, NULL, argv[0]); // Error if extra arguments
        resolve_path(abs_path, argv[1]); // Get the absolute path for the batch file
        resolve_path(prev_batch_path, batch_file); // Get the absolute path for the previous batch file
        if (is_batch && !strcmp(prev_batch_path, abs_path)) { // If recursive batch file detected
            fprintf(stderr, "Warning: commands not execute, it will cause infinite loop\n"); // Warn about infinite loop
            return -5; // Return error code
        }
        batch = fopen(abs_path, "r"); // Open the batch file for reading
        if (!batch) { // If opening the file failed
            print_error(-6, NULL, NULL, NULL, argv[1]); // Print error message
            return -2; // Return error code
        }
        is_batch = 1; // Set batch mode flag
        strcpy(batch_file, argv[1]); // Store the batch file name
        fprintf(stderr, "Turn to execute the commands in batch file \"%s\":\n", batch_file); // Print info message
        if (!output_count) { // If not redirecting output
            shell_loop(batch, NULL, flags); // Run commands from the batch file
        }
        for (i = 0; i < flags[2]; i++) { // If there are output redirections
            shell_loop(batch, output + i, flags); // Run commands with output redirection
            rewind(batch); // Rewind the batch file for the next output file
            output_count--; // Decrement output count
        }
        fclose(batch); // Close the batch file
        fprintf(stderr, "\nExecution of batch file \"%s\" is finished\n", batch_file); // Print completion message
        batch_line = is_batch = 0; // Reset batch line and batch mode flag
    } else if (output_count) { // If output redirection is specified for batch
        is_batch = 0; // Reset batch mode flag
        switch (pid = fork()) { // Fork a new process
            case -1: // If fork failed
                print_error(-9, NULL, NULL, flags, "fork"); // Print error message
            case 0: // Child process
                fprintf(stderr, "Please type commands, the results will be writen into \"%s\":\n", output->file); // Print info message
                shell_loop(stdin, output, flags); // Run shell loop with output redirection
                exit(0); // Exit child process
            default: // Parent process
                waitpid(pid, NULL, WUNTRACED); // Wait for the child process to finish
        }
        if (output_count > 1) { // If there are more output files
            fprintf(stderr, "\n"); // Print a newline
            output_count--; // Decrement output count
            run_batch(argv, input, output + 1, flags); // Recursively handle the next output file
        }
    }
    return 0; // Return success
}

/***********************************************************************
 * Function: builtin_cat
 * ---------------------
 * Implements the 'cat' command to print the contents of files to stdout.
 * Handles input redirection and multiple files.
 ***********************************************************************/
int builtin_cat(char **argv, const IO_Redirect *input, int *flags) {
    FILE *inf; // File pointer for reading files
    char abs_path[PATH_LIMIT]; // Buffer to store the absolute path of the file
    char buf[BUFFER_SIZE]; // Buffer to store each line read from the file
    int j, k; // Loop variables

    // Check if input redirection is specified before arguments
    if (flags[4]) {
        if (argv[1]) // If there are extra arguments after input redirection, print error
            print_error(-2, argv + 1, NULL, NULL, "cat");
        for (j = 0; j < flags[1]; j++) { // Loop through all input files
            resolve_path(abs_path, input[j].file); // Convert the input file path to an absolute path
            inf = fopen(abs_path, "r"); // Open the input file for reading
            if (!inf) { // If opening the file failed
                print_error(-6, NULL, NULL, NULL, input[j].file); // Print error message for file open failure
                return -2; // Return error code
            }
            while (!feof(inf)) { // While not at end of file
                if (fgets(buf, BUFFER_SIZE, inf)) // Read a line from the file
                    fprintf(stdout, "%s", buf); // Print the line to stdout
            }
            fclose(inf); // Close the input file
        }
    } else {
        if (flags[1]) // If input redirection is after arguments, print error
            print_error(-3, NULL, input, flags, "cat");
        if (!argv[1]) { // If no file operand is provided, print error
            print_error(0, NULL, NULL, NULL, "cat: missing file operand");
            return -1; // Return error code
        }
        for (k = 1; argv[k]; k++) { // Loop through all file arguments
            resolve_path(abs_path, argv[k]); // Convert the argument to an absolute path
            inf = fopen(abs_path, "r"); // Open the file for reading
            if (!inf) { // If opening the file failed
                print_error(-6, NULL, NULL, NULL, argv[k]); // Print error message for file open failure
                continue; // Skip to the next file
            }
            while (!feof(inf)) { // While not at end of file
                if (fgets(buf, BUFFER_SIZE, inf)) // Read a line from the file
                    fprintf(stdout, "%s", buf); // Print the line to stdout
            }
            fclose(inf); // Close the file
        }
    }
    return 0; // Return success
}
