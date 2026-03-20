#ifndef _S3_H_
#define _S3_H_

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

// Constants for array sizes, defined for clarity and code readability
#define MAX_LINE 1024
#define MAX_ARGS 128
#define MAX_PROMPT_LEN 256

// Use enum for readable argument indices
enum ArgIndex {
    ARG_PROGNAME,
    ARG_1,
    ARG_2,
    ARG_3,
};

/*
    With inline functions, the compiler replaces the function call with the actual function code.
    Inline improves speed and readability; meant for short functions (a few lines).
    The static here avoids linker errors from multiple definitions (needed with inline).
*/
static inline void reap() {
    wait(NULL);
}

void read_command_line(char line[], const char* lwd);
void construct_shell_prompt(char shell_prompt[], const char* lwd);
void parse_command(char line[], char* args[], int* argsc);

void  child(char* args[], int argsc);
pid_t launch_program(char* args[], int argsc, int in_fd, int out_fd);

// Commands with redirection
typedef enum {
    REDIR_OUT_NONE = 0,
    REDIR_OUT_TRUNC, // >
    REDIR_OUT_APPEND // >>
} REDIR_OUT_MODE;

typedef struct {
    char*          in_file;  // NULL if no <
    char*          out_file; // NULL if no > or >>
    REDIR_OUT_MODE out_mode;
} REDIR_SPEC;

// Look for any redirection operator
int command_with_redirection(const char* line);

// Parse and remove redirection tokens from args[], fill spec
// Returns 0 on success, -1 on error
int parse_redirections(char* args[], int* argsc, REDIR_SPEC* spec);

// Launch with possible input/output redirection
pid_t launch_program_with_redirection(char* args[], int argsc, int in_fd, int out_fd);

// Support for cd
void init_lwd(char* lwd);
int  is_cd(const char* line);
void run_cd(char* args[], int argsc, char* lwd);

int  contains_pipe(const char* line);
int  split_pipeline(char line[], char* cmds[]);
void launch_pipeline(char* cmds[], int cmdsc);

int  is_batch(const char* line);
int  split_batch(char line[], char* cmds[]);
void launch_batch(char* cmds[], int cmdsc, char* lwd);

int   is_subshell_unit(const char* s);
char* strip_outer_brackets(char* s);
void  run_line(char* line, char* lwd);
pid_t launch_subshell(char* unit, int in_fd, int out_fd);

#endif