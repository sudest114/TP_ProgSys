#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define BUFFER_SIZE 1024
#define DECIMAL_BASE 10
#define NUMBER_BUFFER_SIZE (3 * sizeof(unsigned int) + 1)

static const char WELCOME_MESSAGE[] =
    "Welcome to ENSEA Shell.\n"
    "To exit, type 'exit'.\n";

static const char PROMPT[] = "enseash % ";
static const char EXIT_PROMPT_PREFIX[] = "enseash [exit:";
static const char SIGNAL_PROMPT_PREFIX[] = "enseash [sign:";
static const char STATUS_PROMPT_SUFFIX[] = "] % ";
static const char EXIT_COMMAND[] = "exit";
static const char GOODBYE_MESSAGE[] = "Bye bye...\n";

struct command_result {
    int available;
    int status;
};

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

/* Build decimal digits backwards, then write them in their final order. */
static int write_unsigned(unsigned int value)
{
    char buffer[NUMBER_BUFFER_SIZE];
    size_t position = sizeof(buffer);

    do {
        buffer[--position] = (char) ('0' + value % DECIMAL_BASE);
        value /= DECIMAL_BASE;
    } while (value != 0);

    return write_all(STDOUT_FILENO, buffer + position,
                     sizeof(buffer) - position);
}

static int display_welcome(void)
{
    return write_all(STDOUT_FILENO, WELCOME_MESSAGE,
                     sizeof(WELCOME_MESSAGE) - 1);
}

static int display_goodbye(void)
{
    return write_all(STDOUT_FILENO, GOODBYE_MESSAGE,
                     sizeof(GOODBYE_MESSAGE) - 1);
}

static int display_prompt(const struct command_result *previous)
{
    const char *prefix;
    size_t prefix_length;
    unsigned int value;

    if (!previous->available) {
        return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
    }

    if (WIFEXITED(previous->status)) {
        prefix = EXIT_PROMPT_PREFIX;
        prefix_length = sizeof(EXIT_PROMPT_PREFIX) - 1;
        value = (unsigned int) WEXITSTATUS(previous->status);
    } else if (WIFSIGNALED(previous->status)) {
        prefix = SIGNAL_PROMPT_PREFIX;
        prefix_length = sizeof(SIGNAL_PROMPT_PREFIX) - 1;
        value = (unsigned int) WTERMSIG(previous->status);
    } else {
        return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
    }

    if (write_all(STDOUT_FILENO, prefix, prefix_length) == -1) {
        return -1;
    }

    if (write_unsigned(value) == -1) {
        return -1;
    }

    return write_all(STDOUT_FILENO, STATUS_PROMPT_SUFFIX,
                     sizeof(STATUS_PROMPT_SUFFIX) - 1);
}

/* Read input and remove a trailing newline.
 * Returns 1 on success, 0 on EOF, or -1 on error. */
static int read_command(char *buffer, size_t size)
{
    ssize_t bytes_read;

    while (1) {
        bytes_read = read(STDIN_FILENO, buffer, size - 1);

        if (bytes_read < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        break;
    }

    if (bytes_read == 0) {
        return 0;
    }

    buffer[bytes_read] = '\0';

    if (buffer[bytes_read - 1] == '\n') {
        buffer[bytes_read - 1] = '\0';
    }

    return 1;
}

/* Include the terminating null byte to reject names such as "exit123". */
static int is_exit_command(const char *command)
{
    return strncmp(command, EXIT_COMMAND, sizeof(EXIT_COMMAND)) == 0;
}

/* Wait for the specific child and preserve its termination status. */
static int execute_command(const char *command,
                           struct command_result *previous)
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return -1;
    }

    if (pid == 0) {
        execlp(command, command, (char *) NULL);

        /* A successful exec call never returns. */
        perror(command);
        _exit(EXIT_FAILURE);
    }

    int status = 0;

    while (waitpid(pid, &status, 0) == -1) {
        if (errno == EINTR) {
            continue;
        }

        perror("waitpid");
        return -1;
    }

    previous->status = status;
    previous->available = 1;

    return 0;
}

int main(void)
{
    char command[BUFFER_SIZE];
    struct command_result previous = {0, 0};

    if (display_welcome() == -1) {
        perror("Welcome message");
        return EXIT_FAILURE;
    }

    while (1) {
        int read_status;

        if (display_prompt(&previous) == -1) {
            perror("Prompt");
            return EXIT_FAILURE;
        }

        read_status = read_command(command, sizeof(command));

        if (read_status == -1) {
            perror("read");
            return EXIT_FAILURE;
        }

        if (read_status == 0) {
            break;
        }

        /* An empty line preserves the previous command's status. */
        if (command[0] == '\0') {
            continue;
        }

        if (is_exit_command(command)) {
            break;
        }

        if (execute_command(command, &previous) == -1) {
            return EXIT_FAILURE;
        }
    }

    if (display_goodbye() == -1) {
        perror("Goodbye message");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}