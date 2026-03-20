#include "s3.h"

int main(int argc, char* argv[]) {

    // Stores the command line input
    char line[MAX_LINE];

    // Last (previous) working directory
    char lwd[MAX_PROMPT_LEN - 6];

    // Initialises lwd with the cwd (using getcwd)
    init_lwd(lwd);

    while (1) {
        read_command_line(line, lwd);
        run_line(line, lwd);
    }

    return 0;
}