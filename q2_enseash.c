#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static const char WELCOME_MESSAGE[] =
    "Welcome to ENSEA Shell.\n"
    "To exit, type 'exit'.\n";

static const char PROMPT[] = "enseash % ";

/* Retry interrupted writes and handle partial writes. */
static int write_all(int fd, const char *buffer, size_t length)
{
    size_t written = 0;

    while (written < length) {
        ssize_t result = write(fd, buffer + written, length - written);

        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        if (result == 0) {
            errno = EIO;
            return -1;
        }

        written += (size_t) result;
    }

    return 0;
}

static int display_welcome(void)
{
    return write_all(STDOUT_FILENO, WELCOME_MESSAGE,
                     sizeof(WELCOME_MESSAGE) - 1);
}

static int display_prompt(void)
{
    return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
}

int main(void)
{
    if (display_welcome() == -1) {
        perror("Welcome message");
        return EXIT_FAILURE;
    }

    if (display_prompt() == -1) {
        perror("Prompt");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}