/* q6_enseash.c - ENSEA Shell (Q6): executes commands with arguments and
 * displays the previous exit/signal status and elapsed time in milliseconds.
 * Arguments are separated by spaces or tabs; quotes are not interpreted. */

/* Expose POSIX interfaces such as clock_gettime under -std=c11. */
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

/* Maximum number of words, including the executable name. */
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

/* Write all length bytes to fd.
 * Returns 0 on success or -1 on error, with errno set. */
static int write_all(int fd, const char *buffer, size_t length)
{
    size_t written = 0;

    /* A successful write may transfer fewer bytes than requested. */
    while (written < length) {
        ssize_t result = write(fd, buffer + written, length - written);

        if (result < 0) {
            /* An interrupted call can be retried without losing progress. */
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

/* Exclude the terminating null byte when writing a string constant. */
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

/* Format the prompt in memory, then send it to stdout using write_all. */
static int display_prompt(int has_status, int status, long long elapsed_ms)
{
    char prompt[PROMPT_BUFFER_SIZE];
    int length;

    /* No termination status is available before the first command. */
    if (!has_status) {
        return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
    }

    /* Decode the wait status only after checking how the child ended. */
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

    /* snprintf returns the required length, excluding the null byte.
     * Reject formatting errors and output that would not fit. */
    if (length < 0 || (size_t) length >= sizeof(prompt)) {
        errno = EOVERFLOW;
        return -1;
    }

    return write_all(STDOUT_FILENO, prompt, (size_t) length);
}

/* Read input and remove a trailing newline.
 * Returns 1 on success, 0 on EOF, or -1 on error.
 * Assumes an interactive command that fits in the buffer, as in Q5. */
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

    /* Ctrl+D on an empty terminal input line makes read return zero. */
    if (bytes_read == 0) {
        return 0;
    }

    /* read does not append a null character automatically. */
    buffer[bytes_read] = '\0';

    if (buffer[bytes_read - 1] == '\n') {
        buffer[bytes_read - 1] = '\0';
    }

    return 1;
}

/* Include the null byte in the comparison to reject names like "exit123". */
static int is_exit_command(const char *command)
{
    return strncmp(command, EXIT_COMMAND, sizeof(EXIT_COMMAND)) == 0;
}

/* Q6 recognizes spaces and tabs as argument separators. */
static int is_argument_separator(char character)
{
    return character == ' ' || character == '\t';
}

/* Split command in place and store pointers to its words in arguments.
 * capacity includes the slot reserved for the final NULL pointer.
 * Returns 0 on success or -1 if there are too many words.
 * The pointers remain valid while the command buffer is unchanged. */
static int parse_arguments(char *command, char *arguments[], size_t capacity)
{
    size_t count = 0;
    char *cursor = command;

    while (*cursor != '\0') {
        /* Ignore leading and repeated separators instead of producing
         * empty arguments. */
        while (is_argument_separator(*cursor)) {
            cursor++;
        }

        /* Trailing separators may lead directly to the end of input. */
        if (*cursor == '\0') {
            break;
        }

        /* Keep the last array slot available for execvp's NULL sentinel. */
        if (count >= capacity - 1) {
            arguments[count] = NULL;
            errno = E2BIG;
            return -1;
        }

        /* Store the beginning of the word without allocating a copy. */
        arguments[count++] = cursor;

        while (*cursor != '\0' && !is_argument_separator(*cursor)) {
            cursor++;
        }

        /* Terminate the current word and advance to the remaining input. */
        if (*cursor != '\0') {
            *cursor = '\0';
            cursor++;
        }
    }

    /* execvp requires a null-terminated array of argument pointers. */
    arguments[count] = NULL;

    return 0;
}

/* Compute elapsed wall-clock time using monotonic timestamps. */
static long long compute_elapsed_ms(const struct timespec *start,
                                    const struct timespec *end)
{
    long long seconds = (long long) (end->tv_sec - start->tv_sec);
    long long nanoseconds = (long long) (end->tv_nsec - start->tv_nsec);

    /* Borrow one second if the nanosecond component crosses a boundary. */
    if (nanoseconds < 0) {
        seconds -= 1;
        nanoseconds += NS_PER_SECOND;
    }

    /* Integer division truncates the sub-millisecond remainder. */
    return seconds * MS_PER_SECOND + nanoseconds / NS_PER_MS;
}

/* Execute the argument vector in a child and return its status and duration.
 * Returns 0 on successful process handling or -1 on a parent-side error. */
static int execute_command(char *const arguments[], int *status,
                           long long *elapsed_ms)
{
    struct timespec start_time;
    struct timespec end_time;
    pid_t pid;
    int child_status = 0;

    /* Include process creation and waiting in the elapsed duration.
     * CLOCK_MONOTONIC is unaffected by changes to the system calendar time. */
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
        /* Child: replace the process image with the requested program.
         * arguments[0] identifies the executable; arguments supplies argv.
         * The 'p' variant searches PATH when the name contains no slash. */
        execvp(arguments[0], arguments);

        /* Reached only if execvp fails. _exit prevents the child from
         * running the parent's normal exit handlers. */
        perror(arguments[0]);
        _exit(EXIT_FAILURE);
    }

    /* Parent: wait for this specific child before displaying a new prompt. */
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

    /* Return both results through the pointers provided by main. */
    *status = child_status;
    *elapsed_ms = compute_elapsed_ms(&start_time, &end_time);

    return 0;
}

/* Read, parse, execute, and wait repeatedly until exit or end-of-file. */
int main(void)
{
    char command[BUFFER_SIZE];

    /* One extra element holds the NULL pointer required by execvp. */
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

        /* Reject excessive arguments before creating any child process. */
        if (parse_arguments(command, arguments, MAX_ARGUMENTS + 1) == -1) {
            perror("parse_arguments");
            continue;
        }

        /* Empty or whitespace-only input preserves the previous result. */
        if (arguments[0] == NULL) {
            continue;
        }

        /* Handle exit in the parent so that the shell itself terminates.
         * This implementation accepts exit without additional arguments. */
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

        /* Even a failed external command provides a valid child status. */
        has_status = 1;
    }

    /* Both exit and EOF reach the same shutdown path. */
    if (display_goodbye() == -1) {
        perror("Goodbye message");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}