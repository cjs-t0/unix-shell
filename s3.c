#include "s3.h"

void construct_shell_prompt(char shell_prompt[], const char* lwd) {
    char cwd[MAX_PROMPT_LEN];
    if (getcwd(cwd, MAX_PROMPT_LEN) == NULL) {
        strcpy(cwd, "?");
    }
    // Print formatted text (with maximum length) into a string; %s gets replaced by cwd
    snprintf(shell_prompt, MAX_PROMPT_LEN, "[%s s3]$ ", cwd);
}

// Prints a shell prompt and reads input from the user
void read_command_line(char line[], const char* lwd) {
    char shell_prompt[MAX_PROMPT_LEN];
    construct_shell_prompt(shell_prompt, lwd);
    printf("%s", shell_prompt);

    if (fgets(line, MAX_LINE, stdin) == NULL) {
        perror("fgets failed");
        exit(1);
    }
    // Remove newline (enter)
    line[strlen(line) - 1] = '\0';
}

void parse_command(char line[], char* args[], int* argsc) {
    /*
        Implements simple tokenization (space delimited).
        strtok puts '\0' (null) characters within the existing storage to split it into logical
        cstrings.
    */
    char* token = strtok(line, " ");
    *argsc      = 0;
    while (token != NULL && *argsc < MAX_ARGS - 1) {
        args[(*argsc)++] = token;
        token = strtok(NULL, " "); // Tells strtok() to continue where it left off on the same
                                   // string; returns next token (or NULL if none)
    }

    args[*argsc] = NULL; // args must be null-terminated
}

void child(char* args[], int argsc) {
    execvp(args[ARG_PROGNAME], args);
    perror("execvp");
    _exit(127);
}

pid_t launch_program(char* args[], int argsc, int in_fd, int out_fd) {
    /*
        args[0] points to the first character of the first word.
        But because C strings are null-terminated arrays of characters, strcmp knows to keep reading
        until the '\0'.
    */
    if (argsc > 0 && strcmp(args[0], "exit") == 0) {
        exit(0); // Handle exit command
    }

    if (argsc == 0 || args[0] == NULL) {
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork failed");
        exit(1);
    } else if (pid == 0) {
        if (in_fd != -1) {
            if (dup2(in_fd, STDIN_FILENO) < 0) {
                perror("dup2 in");
                _exit(1);
            }
            close(in_fd);
        }
        if (out_fd != -1) {
            if (dup2(out_fd, STDOUT_FILENO) < 0) {
                perror("dup2 out");
                _exit(1);
            }
            close(out_fd);
        }
        child(args, argsc);
    } else {
        return pid; // Caller is responsible for waitpid
    }

    return pid; // Just to avoid warning (not logically reachable)
}

int command_with_redirection(const char* line) {
    if (!line) {
        return 0;
    }

    return (strstr(line, ">>") != NULL) || (strchr(line, '<') != NULL) ||
           (strchr(line, '>') != NULL);
}

static void remove_two_tokens(char* args[], int* argsc, int i) {
    for (int j = i; j + 2 <= *argsc; ++j) {
        args[j] = args[j + 2];
    }

    *argsc -= 2;
    if (*argsc < 0) {
        *argsc = 0;
    }
}

int parse_redirections(char* args[], int* argsc, REDIR_SPEC* spec) {
    spec->in_file  = NULL;
    spec->out_file = NULL;
    spec->out_mode = REDIR_OUT_NONE;

    for (int i = 0; i < *argsc;) {
        char* t = args[i];
        if (t == NULL) {
            break;
        }

        if (strcmp(t, "<") == 0) {
            if (spec->in_file) {
                // Allows us to print error to terminal (stdout has been redirected but we still
                // want to see errors)
                fprintf(stderr, "redirection: multiple input '<' not supported\n");
                return -1;
            }
            if (i + 1 >= *argsc || args[i + 1] == NULL) {
                fprintf(stderr, "redirection: missing filename after '<'\n");
                return -1;
            }
            spec->in_file = args[i + 1];
            remove_two_tokens(args, argsc, i);
            /*
                Go to next iteration of loop (same value of i) because of shift.
                New argument has been shifted into the same index.
            */
            continue;
        }

        if (strcmp(t, ">>") == 0 || strcmp(t, ">") == 0) {
            if (spec->out_file) {
                fprintf(stderr, "redirection: multiple output redirections not supported\n");
                return -1;
            }
            if (i + 1 >= *argsc || args[i + 1] == NULL) {
                fprintf(stderr, "redirection: missing filename after '%s'\n", t);
                return -1;
            }
            spec->out_file = args[i + 1];
            spec->out_mode = (t[1] == '>') ? REDIR_OUT_APPEND : REDIR_OUT_TRUNC;
            remove_two_tokens(args, argsc, i);
            continue;
        }

        i++;
    }

    return 0;
}

static void child_with_redirections(char* args[], const REDIR_SPEC* spec) {
    int fd;

    if (spec->in_file) {
        fd = open(spec->in_file, O_RDONLY);
        if (fd < 0) {
            perror("open <");
            _exit(1);
        }
        if (dup2(fd, STDIN_FILENO) < 0) {
            perror("dup2 stdin");
            _exit(1);
        }
        close(fd);
    }

    if (spec->out_file) {
        int flags = O_WRONLY | O_CREAT;
        if (spec->out_mode == REDIR_OUT_TRUNC) {
            flags |= O_TRUNC;
        }
        if (spec->out_mode == REDIR_OUT_APPEND) {
            flags |= O_APPEND;
        }
        fd = open(spec->out_file, flags,
                  0644); // Need to specify permissions for O_CREAT (0644 is octal)
        if (fd < 0) {
            perror("open > / >>");
            _exit(1);
        }
        if (dup2(fd, STDOUT_FILENO) < 0) {
            perror("dup2 stdout");
            _exit(1);
        }
        close(fd);
    }

    execvp(args[ARG_PROGNAME], args);
    perror("execvp");
    _exit(127);
}

pid_t launch_program_with_redirection(char* args[], int argsc, int in_fd, int out_fd) {
    if (argsc > 0 && strcmp(args[0], "exit") == 0) {
        exit(0); // Handle exit command
    }

    if (argsc == 0 || args[0] == NULL) {
        return -1;
    }

    REDIR_SPEC spec;
    if (parse_redirections(args, &argsc, &spec) < 0) {
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork failed");
        exit(1);
    } else if (pid == 0) {
        if (in_fd != -1) {
            if (dup2(in_fd, STDIN_FILENO) < 0) {
                perror("dup2 in");
                _exit(1);
            }
            close(in_fd);
        }
        if (out_fd != -1) {
            if (dup2(out_fd, STDOUT_FILENO) < 0) {
                perror("dup2 out");
                _exit(1);
            }
            close(out_fd);
        }
        child_with_redirections(args, &spec);
    } else {
        return pid; // Caller is responsible for waitpid
    }

    return pid; // Just to avoid warning (not logically reachable)
}

void init_lwd(char* lwd) {
    // MAX_PROMPT_LEN - 6 because of the extra [ s3]$ characters in shell prompt
    if (getcwd(lwd, MAX_PROMPT_LEN - 6) == NULL) {
        perror("getcwd failed");
        exit(1);
    }

    return;
}

int is_cd(const char* line) {
    if (!line)
        return 0;

    // Moves the pointer to the first non-space
    while (*line == ' ')
        line++;

    /*
        Check if the first two characters are cd (strncmp compares first n characters).
        Then make sure that cd is not followed by another non-space.
    */
    return (strncmp(line, "cd", 2) == 0) && (line[2] == '\0' || line[2] == ' ');
}

void run_cd(char* args[], int argsc, char* lwd) {
    char cwd[MAX_PROMPT_LEN];
    if (getcwd(cwd, MAX_PROMPT_LEN) == NULL) {
        perror("getcwd failed");
        return;
    }

    if (argsc > 1 && strcmp(args[1], "-") == 0) {
        if (chdir(lwd) != 0) { // chdir returns 0 on success
            perror("cd - failed");
            return; // exit(1) would terminate the shell (since cd is executed in the parent shell
                    // process)
        }
    } else if (argsc == 1 || args[1] == NULL) {
        char* home = getenv("HOME");
        if (home == NULL) {
            perror("unable to get home directory");
            return;
        }
        if (chdir(home) != 0) {
            perror("cd failed");
            return;
        }
    } else {
        if (chdir(args[1]) != 0) {
            perror("cd failed");
            return;
        }
    }

    strcpy(lwd, cwd); // Update last working directory
}

int contains_pipe(const char* line) {
    int depth = 0;
    for (const char* p = line; *p; p++) {
        if (*p == '(') {
            depth++;
        } else if (*p == ')' && depth > 0) {
            depth--;
        } else if (*p == '|' && depth == 0) {
            return 1;
        }
    }
    return 0;
}

static char* trim(char* s) {
    while (*s == ' ')
        s++; // Skip leading spaces

    char* end = s + strlen(s);
    while (end > s && end[-1] == ' ')
        --end; // Move end of string to before trailing spaces
    *end = '\0';

    return s;
}

static int split_with_depth(char line[], char sep, char* out[]) {
    int   depth = 0;
    int   n     = 0;
    char* start = line;
    char* p     = line;

    while (1) {
        char c = *p;

        if (c == '(') {
            depth++;
        } else if (c == ')') {
            if (depth > 0)
                depth--;
        }

        if ((c == sep && depth == 0) || c == '\0') {
            // Terminate this piece
            *p = '\0';
            if (*start != '\0' && n < MAX_ARGS) {
                out[n++] = trim(start);
            }
            if (c == '\0' || n >= MAX_ARGS) {
                break;
            }
            start = p + 1;
        }

        if (c == '\0') {
            break;
        }

        p++;
    }

    return n;
}

int split_pipeline(char line[], char* cmds[]) {
    return split_with_depth(line, '|', cmds);
}

void launch_pipeline(char* cmds[], int cmdsc) {
    /*
        Pipe redirection happens in the child because the child transforms into the command.
        Redirection overrides pipe connection; parse redirections after creating pipes.
    */

    int   prev_read = -1;
    pid_t pids[MAX_ARGS];
    int   npids = 0; // Number of pids

    for (int i = 0; i < cmdsc; i++) {
        int fd[2]     = {-1, -1};
        int need_pipe = (i < cmdsc - 1);

        if (need_pipe && pipe(fd) < 0) {
            perror("pipe failed");
            exit(1);
        }

        // Make a copy of cmds so that we can call parse_commands but also keep cmds unchanged
        char unit[MAX_LINE];
        strncpy(unit, cmds[i], sizeof(unit) - 1);
        unit[sizeof(unit) - 1] = '\0';

        int in_fd  = (i == 0) ? -1 : prev_read;
        int out_fd = (i == cmdsc - 1) ? -1 : fd[1];

        pid_t pid;

        if (is_subshell_unit(unit)) {
            pid = launch_subshell(unit, in_fd, out_fd);
        } else {
            char* args[MAX_ARGS];
            int   argsc = 0;
            parse_command(unit, args, &argsc);
            if (argsc == 0 || args[0] == NULL) {
                // Close what we need and continue
                if (need_pipe) {
                    close(fd[0]);
                    close(fd[1]);
                }
                if (prev_read != -1) {
                    close(prev_read);
                    prev_read = -1;
                }
                continue;
            }

            if (command_with_redirection(cmds[i])) {
                pid = launch_program_with_redirection(args, argsc, in_fd, out_fd);
            } else {
                pid = launch_program(args, argsc, in_fd, out_fd);
            }
        }

        if (pid > 0)
            pids[npids++] = pid;

        // Parent closes ends it doesn't need (parent has its own ends to close)
        if (out_fd != -1)
            close(out_fd);
        if (prev_read != -1)
            close(prev_read);

        prev_read = need_pipe ? fd[0] : -1; // Keep new read end for next stage
    }

    if (prev_read != -1)
        close(prev_read);

    // Wait for all pipeline children
    for (int i = 0; i < npids; i++) {
        waitpid(pids[i], NULL, 0);
    }
}

int is_batch(const char* line) {
    int depth = 0;
    for (const char* p = line; *p; p++) {
        if (*p == '(') {
            depth++;
        } else if (*p == ')' && depth > 0) {
            depth--;
        } else if (*p == ';' && depth == 0) {
            return 1;
        }
    }
    return 0;
}

int split_batch(char line[], char* cmds[]) {
    return split_with_depth(line, ';', cmds);
}

void launch_batch(char* cmds[], int cmdsc, char* lwd) {
    for (int i = 0; i < cmdsc; i++) {
        char* args[MAX_ARGS];
        int   argsc = 0;
        char  unit[MAX_LINE];
        strncpy(unit, cmds[i], sizeof(unit) - 1);
        unit[sizeof(unit) - 1] = '\0';

        if (is_subshell_unit(unit)) {
            pid_t pid = launch_subshell(unit, -1, -1);
            if (pid > 0)
                waitpid(pid, NULL, 0);
        } else if (is_cd(unit)) {
            parse_command(unit, args, &argsc);
            run_cd(args, argsc, lwd);
        } else if (contains_pipe(unit)) {
            char* cmds_p[MAX_ARGS];
            int   n = split_pipeline(unit, cmds_p);
            if (n > 0)
                launch_pipeline(cmds_p, n);
        } else {
            parse_command(unit, args, &argsc);

            pid_t pid;
            if (command_with_redirection(cmds[i])) {
                pid = launch_program_with_redirection(args, argsc, -1, -1);
            } else {
                pid = launch_program(args, argsc, -1, -1);
            }

            if (pid > 0)
                waitpid(pid, NULL, 0);
        }
    }
}

static const char* skip_spaces(const char* s) {
    while (*s == ' ' || *s == '\t')
        s++;
    return s;
}

int is_subshell_unit(const char* s) {
    if (!s)
        return 0;

    s = skip_spaces(s);
    if (*s != '(')
        return 0;

    int         depth = 0;
    const char* p     = s;
    const char* match = NULL;

    while (*p) {
        if (*p == '(') {
            depth++;
        } else if (*p == ')') {
            depth--;
            if (depth == 0) {
                match = p;
                break;
            }
            if (depth < 0)
                return 0;
        }
        p++;
    }

    if (!match)
        return 0; // No matching ')'

    // Ensure only spaces after the closing ')'
    p = match + 1;
    p = skip_spaces(p);
    return (*p == '\0'); // True only if nothing else
}

char* strip_outer_brackets(char* s) {
    s = (char*)skip_spaces(s);
    if (*s != '(')
        return s;

    char* start = s + 1;
    int   depth = 1;
    char* p     = start;

    while (*p && depth > 0) {
        if (*p == '(') {
            depth++;
        } else if (*p == ')') {
            depth--;
        }
        p++;
    }

    if (depth != 0) {
        // Incorrect brackets (mismatch of opening/closing); just return original
        return s;
    }

    char* end = p - 1; // This is the ')'
    // Trim trailing spaces before ')'
    while (end > start && (end[-1] == ' ' || end[-1] == '\t')) {
        end--;
    }
    *end = '\0'; // Null-terminate inner command

    return start;
}

void run_line(char* line, char* lwd) {
    char* args[MAX_ARGS];
    int   argsc;

    if (is_batch(line)) {
        char* cmds[MAX_ARGS];
        int   n = split_batch(line, cmds);
        if (n > 0)
            launch_batch(cmds, n, lwd);
    } else if (is_cd(line)) {
        parse_command(line, args, &argsc);
        run_cd(args, argsc, lwd);
    } else if (contains_pipe(line)) {
        char* cmds[MAX_ARGS];
        int   n = split_pipeline(line, cmds);
        if (n > 0)
            launch_pipeline(cmds, n);
    } else if (command_with_redirection(line)) {
        parse_command(line, args, &argsc);
        pid_t pid = launch_program_with_redirection(args, argsc, -1, -1);
        if (pid > 0)
            waitpid(pid, NULL, 0);
    } else {
        parse_command(line, args, &argsc);
        pid_t pid = launch_program(args, argsc, -1, -1);
        if (pid > 0)
            waitpid(pid, NULL, 0);
    }
}

pid_t launch_subshell(char* unit, int in_fd, int out_fd) {
    char inside[MAX_LINE];
    strncpy(inside, unit, sizeof(inside) - 1);
    inside[sizeof(inside) - 1] = '\0';

    char* cmd = strip_outer_brackets(inside); // Now cmd is the inside

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork subshell");
        return -1;
    } else if (pid == 0) {
        // CHILD: make a private lwd for the subshell (so that cd in subshell doesn't affect parent)
        char lwd_sub[MAX_PROMPT_LEN - 6];
        if (getcwd(lwd_sub, sizeof(lwd_sub)) == NULL) {
            perror("getcwd subshell");
            _exit(1);
        }

        if (in_fd != -1) {
            if (dup2(in_fd, STDIN_FILENO) < 0) {
                perror("dup2 in subshell");
                _exit(1);
            }
        }
        if (out_fd != -1) {
            if (dup2(out_fd, STDOUT_FILENO) < 0) {
                perror("dup2 out subshell");
                _exit(1);
            }
        }

        // Close original fds if needed
        if (in_fd != -1)
            close(in_fd);
        if (out_fd != -1)
            close(out_fd);

        // Now run the inner line using the same logic as the main shell
        run_line(cmd, lwd_sub);
        _exit(0);
    }

    // PARENT
    return pid;
}