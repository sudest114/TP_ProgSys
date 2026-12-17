/* q5_enseash.c - ENSEA Shell (Q5): executes single-word commands and shows
 * the previous exit/signal status and execution time in milliseconds. */

/* Expose clock_gettime, CLOCK_MONOTONIC, and struct timespec under -std=c11. */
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
#define MS_PER_SECOND 1000LL
#define NS_PER_MS 1000000LL
#define NS_PER_SECOND 1000000000LL

static const char WELCOME_MESSAGE[] =
    "Welcome to ENSEA Shell.\n"
    "To exit, type 'exit'.\n";

static const char PROMPT[] = "enseash % ";
static const char EXIT_COMMAND[] = "exit";
static const char GOODBYE_MESSAGE[] = "Bye bye...\n";

/* Write all `length` bytes to `fd`, handling partial and interrupted writes. */
static int write_all(int fd, const char *buffer, size_t length)
{
    size_t written = 0;

    /* Loop until the entire buffer has been written. */
    while (written < length) {
        ssize_t result = write(fd, buffer + written, length - written);

        if (result < 0) {
            /* Retry if interrupted by a signal; fail otherwise. */
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }

        /* Abort on zero-byte write to avoid an infinite loop. */
        if (result == 0) {
            errno = EIO;
            return -1;
        }

        written += (size_t) result;
    }

    return 0;
}

/* Display the welcome banner on stdout. */
static int display_welcome(void)
{
    return write_all(STDOUT_FILENO, WELCOME_MESSAGE,
                     sizeof(WELCOME_MESSAGE) - 1);
}

/* Display the exit message on stdout. */
static int display_goodbye(void)
{
    return write_all(STDOUT_FILENO, GOODBYE_MESSAGE,
                     sizeof(GOODBYE_MESSAGE) - 1);
}

/* Format and display the prompt with status/signal and elapsed time in ms. */
static int display_prompt(int has_status, int status, long long elapsed_ms)
{
    char prompt[PROMPT_BUFFER_SIZE];
    int length;

    /* Initial prompt before any command has run. */
    if (!has_status) {
        return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
    }

    if (WIFEXITED(status)) {
        /* Normal exit. */
        length = snprintf(prompt, sizeof(prompt),
                          "enseash [exit:%d|%lldms] %% ",
                          WEXITSTATUS(status), elapsed_ms);
    } else if (WIFSIGNALED(status)) {
        /* Terminated by a signal. */
        length = snprintf(prompt, sizeof(prompt),
                          "enseash [sign:%d|%lldms] %% ",
                          WTERMSIG(status), elapsed_ms);
    } else {
        /* Fallback for any other status. */
        return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
    }

    /* Check for formatting error or buffer truncation. */
    if (length < 0 || (size_t) length >= sizeof(prompt)) {
        errno = EOVERFLOW;
        return -1;
    }

    return write_all(STDOUT_FILENO, prompt, (size_t) length);
}

/* Read one line from stdin and strip '\n'. Returns 1, 0 (EOF), or -1 (error). */
static int read_command(char *buffer, size_t size)
{
    ssize_t bytes_read;

    /* Retry read() if interrupted by a signal. */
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

    /* End-of-file (<Ctrl>+D). */
    if (bytes_read == 0) {
        return 0;
    }

    buffer[bytes_read] = '\0';

    /* Strip trailing newline so the command name matches the executable. */
    if (buffer[bytes_read - 1] == '\n') {
        buffer[bytes_read - 1] = '\0';
    }

    return 1;
}

/* Check whether `command` matches the built-in "exit" command exactly. */
static int is_exit_command(const char *command)
{
    return strncmp(command, EXIT_COMMAND, sizeof(EXIT_COMMAND)) == 0;
}

/* Compute elapsed time in milliseconds between two monotonic timestamps. */
static long long compute_elapsed_ms(const struct timespec *start,
                                    const struct timespec *end)
{
    long long seconds = (long long) (end->tv_sec - start->tv_sec);
    long long nanoseconds = (long long) (end->tv_nsec - start->tv_nsec);

    /* Borrow 1 second when crossing a second boundary. */
    if (nanoseconds < 0) {
        seconds -= 1;
        nanoseconds += NS_PER_SECOND;
    }

    return seconds * MS_PER_SECOND + nanoseconds / NS_PER_MS;
}

/* Fork a child to run `command` and measure its execution time in the parent. */
static int execute_command(const char *command, int *status,
                           long long *elapsed_ms)
{
    struct timespec start_time;
    struct timespec end_time;
    pid_t pid;
    int child_status = 0;

    /* Start timing before creating the child process. */
    if (clock_gettime(CLOCK_MONOTONIC, &start_time) == -1) {
        perror("clock_gettime start");
        return -1;
    }

    /* Spawn child process. */
    pid = fork();
    if (pid < 0) {
        perror("fork");
        return -1;
    }

    /* Start of child process: replace image with `command`. */
    if (pid == 0) {
        execlp(command, command, (char *) NULL);
        perror(command);
        _exit(EXIT_FAILURE); /* End of child if execlp() fails. */
    }

    /* Parent process: wait for the child, retrying on EINTR. */
    while (wait(&child_status) == -1) {
        if (errno != EINTR) {
            perror("wait");
            return -1;
        }
    }

    /* End of child execution: stop timing and return results. */
    if (clock_gettime(CLOCK_MONOTONIC, &end_time) == -1) {
        perror("clock_gettime end");
        return -1;
    }

    *status = child_status;
    *elapsed_ms = compute_elapsed_ms(&start_time, &end_time);
    return 0;
}

/* Entry point: print welcome, run the REPL loop, and exit cleanly. */
int main(void)
{
    char command[BUFFER_SIZE];
    int has_status = 0;
    int last_status = 0;
    long long last_elapsed_ms = 0;

    /* Startup: display welcome message. */
    if (display_welcome() == -1) {
        perror("Welcome message");
        return EXIT_FAILURE;
    }

    /* Main REPL loop. */
    while (1) {
        int read_status;

        if (display_prompt(has_status, last_status, last_elapsed_ms) == -1) {
            perror("Prompt");
            return EXIT_FAILURE;
        }

        /* Read command; stop on EOF (<Ctrl>+D) or abort on error. */
        read_status = read_command(command, sizeof(command));
        if (read_status == -1) {
            perror("read");
            return EXIT_FAILURE;
        }
        if (read_status == 0) {
            break;
        }

        /* Skip empty line to keep previous status and timing. */
        if (command[0] == '\0') {
            continue;
        }

        /* Handle built-in "exit" in the parent process. */
        if (is_exit_command(command)) {
            break;
        }

        /* Run external command and mark that a status is available. */
        if (execute_command(command, &last_status, &last_elapsed_ms) == -1) {
            return EXIT_FAILURE;
        }

        has_status = 1;
    }

    /* Shutdown: single exit message for both "exit" and <Ctrl>+D. */
    if (display_goodbye() == -1) {
        perror("Goodbye message");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}