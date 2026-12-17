#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define BUFFER_SIZE 1024
#define PROMPT_BUFFER_SIZE 128

/* Includes the command name; an extra slot is reserved for NULL. */
#define MAX_ARGUMENTS 64

#define MS_PER_SECOND 1000LL
#define NS_PER_MS 1000000LL
#define NS_PER_SECOND 1000000000LL

static const char WELCOME_MESSAGE[] =
    "Welcome to ENSEA Shell.\n"
    "To exit, type 'exit'.\n";

static const char PROMPT[] = "enseash % ";
static const char EXIT_COMMAND[] = "exit";
static const char GOODBYE_MESSAGE[] = "Bye bye...\n";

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

static int display_goodbye(void)
{
    return write_all(STDOUT_FILENO, GOODBYE_MESSAGE,
                     sizeof(GOODBYE_MESSAGE) - 1);
}

/* Format the prompt in memory, then write it to standard output. */
static int display_prompt(int has_status, int status, long long elapsed_ms)
{
    char prompt[PROMPT_BUFFER_SIZE];
    int length;

    if (!has_status) {
        return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
    }

    if (WIFEXITED(status)) {
        length = snprintf(prompt, sizeof(prompt),
                          "enseash [exit:%d|%lldms] %% ",
                          WEXITSTATUS(status), elapsed_ms);
    } else if (WIFSIGNALED(status)) {
        length = snprintf(prompt, sizeof(prompt),
                          "enseash [sign:%d|%lldms] %% ",
                          WTERMSIG(status), elapsed_ms);
    } else {
        return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
    }

    if (length < 0 || (size_t) length >= sizeof(prompt)) {
        errno = EOVERFLOW;
        return -1;
    }

    return write_all(STDOUT_FILENO, prompt, (size_t) length);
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

static int is_exit_command(const char *command)
{
    return strncmp(command, EXIT_COMMAND, sizeof(EXIT_COMMAND)) == 0;
}

static int is_argument_separator(char character)
{
    return character == ' ' || character == '\t';
}

/* Split in place, keeping one array slot for the final null pointer. */
static int parse_arguments(char *command, char *arguments[], size_t capacity)
{
    size_t count = 0;
    char *cursor = command;

    while (*cursor != '\0') {
        while (is_argument_separator(*cursor)) {
            cursor++;
        }

        if (*cursor == '\0') {
            break;
        }

        if (count >= capacity - 1) {
            arguments[count] = NULL;
            errno = E2BIG;
            return -1;
        }

        arguments[count++] = cursor;

        while (*cursor != '\0' && !is_argument_separator(*cursor)) {
            cursor++;
        }

        if (*cursor != '\0') {
            *cursor = '\0';
            cursor++;
        }
    }

    arguments[count] = NULL;

    return 0;
}

/* Compute elapsed time between two monotonic timestamps. */
static long long compute_elapsed_ms(const struct timespec *start,
                                    const struct timespec *end)
{
    long long seconds = (long long) (end->tv_sec - start->tv_sec);
    long long nanoseconds = (long long) (end->tv_nsec - start->tv_nsec);

    if (nanoseconds < 0) {
        seconds -= 1;
        nanoseconds += NS_PER_SECOND;
    }

    return seconds * MS_PER_SECOND + nanoseconds / NS_PER_MS;
}

/* Execute an argument vector and measure elapsed time in the parent. */
static int execute_command(char *const arguments[], int *status,
                           long long *elapsed_ms)
{
    struct timespec start_time;
    struct timespec end_time;
    pid_t pid;
    int child_status = 0;

    if (clock_gettime(CLOCK_MONOTONIC, &start_time) == -1) {
        perror("clock_gettime start");
        return -1;
    }

    pid = fork();

    if (pid < 0) {
        perror("fork");
        return -1;
    }

    if (pid == 0) {
        execvp(arguments[0], arguments);

        /* A successful exec call never returns. */
        perror(arguments[0]);
        _exit(EXIT_FAILURE);
    }

    while (waitpid(pid, &child_status, 0) == -1) {
        if (errno == EINTR) {
            continue;
        }

        perror("waitpid");
        return -1;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &end_time) == -1) {
        perror("clock_gettime end");
        return -1;
    }

    *status = child_status;
    *elapsed_ms = compute_elapsed_ms(&start_time, &end_time);

    return 0;
}

int main(void)
{
    char command[BUFFER_SIZE];
    char *arguments[MAX_ARGUMENTS + 1];

    int has_status = 0;
    int last_status = 0;
    long long last_elapsed_ms = 0;

    if (display_welcome() == -1) {
        perror("Welcome message");
        return EXIT_FAILURE;
    }

    while (1) {
        int read_status;

        if (display_prompt(has_status, last_status, last_elapsed_ms) == -1) {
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

        if (parse_arguments(command, arguments, MAX_ARGUMENTS + 1) == -1) {
            perror("parse_arguments");
            continue;
        }

        /* Ignore empty lines and lines containing only separators. */
        if (arguments[0] == NULL) {
            continue;
        }

        if (is_exit_command(arguments[0])) {
            if (arguments[1] != NULL) {
                errno = EINVAL;
                perror("exit takes no arguments");
                continue;
            }

            break;
        }

        if (execute_command(arguments, &last_status, &last_elapsed_ms) == -1) {
            return EXIT_FAILURE;
        }

        has_status = 1;
    }

    if (display_goodbye() == -1) {
        perror("Goodbye message");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}