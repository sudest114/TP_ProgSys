/* q1_enseash.c - Display the welcome banner and a simple prompt. */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* Store messages in named constants instead of repeating string literals. */
static const char WELCOME_MESSAGE[] =
    "Welcome to ENSEA Shell.\n"
    "To exit, type 'exit'.\n";

static const char PROMPT[] = "enseash % ";

/* Write the whole buffer, even if a write transfers only part of it.
 * Returns 0 on success or -1 on error, with errno set. */
static int write_all(int fd, const char *buffer, size_t length)
{
    size_t written = 0;

    while (written < length) {
        /* Resume at the first byte that has not yet been written. */
        ssize_t result = write(fd, buffer + written, length - written);

        if (result < 0) {
            /* Retry interrupted calls while preserving previous progress. */
            if (errno == EINTR) {
                continue;
            }

            return -1;
        }

        /* A zero-byte write would otherwise prevent the loop from ending. */
        if (result == 0) {
            errno = EIO;
            return -1;
        }

        written += (size_t) result;
    }

    return 0;
}

/* Exclude the terminating null byte when writing the message.
 * STDOUT_FILENO identifies the standard output descriptor. */
static int display_welcome(void)
{
    return write_all(STDOUT_FILENO, WELCOME_MESSAGE,
                     sizeof(WELCOME_MESSAGE) - 1);
}

/* Leave the cursor on the same line for the next command. */
static int display_prompt(void)
{
    return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
}

/* Q1 only displays the banner and prompt; it does not read commands. */
int main(void)
{
    if (display_welcome() == -1) {
        /* perror reports the error associated with the current errno. */
        perror("Welcome message");
        return EXIT_FAILURE;
    }

    if (display_prompt() == -1) {
        perror("Prompt");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}