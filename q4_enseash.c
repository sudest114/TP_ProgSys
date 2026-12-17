/* q4_enseash.c - Display the previous exit code or termination signal. */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define BUFFER_SIZE 1024
#define DECIMAL_BASE 10

/* Conservative decimal buffer capacity for the Linux unsigned int type. */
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

/* Keep the encoded status together with a flag indicating its availability. */
struct command_result {
    int available;
    int status;
};

/* Write the whole buffer, handling partial and interrupted writes.
 * Returns 0 on success or -1 on error, with errno set. */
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

        /* Avoid an infinite loop if the write makes no progress. */
        if (result == 0) {
            errno = EIO;
            return -1;
        }

        written += (size_t) result;
    }

    return 0;
}

/* Convert the number to decimal without printf.
 * The do-while also emits one digit when value is zero. */
static int write_unsigned(unsigned int value)
{
    char buffer[NUMBER_BUFFER_SIZE];
    size_t position = sizeof(buffer);

    /* Remainders provide digits from right to left, so fill backwards. */
    do {
        buffer[--position] = (char) ('0' + value % DECIMAL_BASE);
        value /= DECIMAL_BASE;
    } while (value != 0);

    /* Write only the populated suffix of the buffer.
     * No null terminator is needed because write_all receives a length. */
    return write_all(STDOUT_FILENO, buffer + position,
                     sizeof(buffer) - position);
}

/* Exclude the terminating null byte when writing string constants. */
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

/* Decode the previous child's status and construct the next prompt. */
static int display_prompt(const struct command_result *previous)
{
    const char *prefix;
    size_t prefix_length;
    unsigned int value;

    /* The first prompt has no result to display. */
    if (!previous->available) {
        return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
    }

    /* The raw wait status is encoded. Extract a value only after checking
     * whether the child exited normally or was terminated by a signal. */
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

    /* Each output operation is checked before writing the next part. */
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
 * Returns 1 on success, 0 on EOF, or -1 on error.
 * This retains Q2's assumption of short interactive input lines. */
static int read_command(char *buffer, size_t size)
{
    ssize_t bytes_read;

    while (1) {
        /* Reserve one byte for the terminating null character. */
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

    /* The terminal newline must not be part of the executable name. */
    if (buffer[bytes_read - 1] == '\n') {
        buffer[bytes_read - 1] = '\0';
    }

    return 1;
}

/* Compare the terminating null byte too: exit123 must not match exit. */
static int is_exit_command(const char *command)
{
    return strncmp(command, EXIT_COMMAND, sizeof(EXIT_COMMAND)) == 0;
}

/* Run one command and return its termination information through previous.
 * Returns -1 on a process-management error, otherwise 0. */
static int execute_command(const char *command,
                           struct command_result *previous)
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return -1;
    }

    if (pid == 0) {
        /* Replace the child's program, searching PATH for the executable. */
        execlp(command, command, (char *) NULL);

        /* A successful exec call never returns. */
        perror(command);

        /* Terminate the child without running normal exit handlers. */
        _exit(EXIT_FAILURE);
    }

    int status = 0;

    /* Wait for this specific child and retry interrupted waits. */
    while (waitpid(pid, &status, 0) == -1) {
        if (errno == EINTR) {
            continue;
        }

        perror("waitpid");
        return -1;
    }

    /* Publish the status only after waitpid has returned successfully. */
    previous->status = status;
    previous->available = 1;

    return 0;
}

/* Preserve the latest child result between iterations of the shell loop. */
int main(void)
{
    char command[BUFFER_SIZE];

    /* available starts at zero: no previous command has run yet. */
    struct command_result previous = {0, 0};

    if (display_welcome() == -1) {
        perror("Welcome message");
        return EXIT_FAILURE;
    }

    while (1) {
        int read_status;

        /* Pass the previous result without modifying it. */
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

        /* Exit is handled by the parent before creating a child. */
        if (is_exit_command(command)) {
            break;
        }

        /* The function updates previous through its address. */
        if (execute_command(command, &previous) == -1) {
            return EXIT_FAILURE;
        }
    }

    /* Shared normal shutdown path for exit and EOF. */
    if (display_goodbye() == -1) {
        perror("Goodbye message");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}