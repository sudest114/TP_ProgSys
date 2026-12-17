/* q3_enseash.c - Add exit and a goodbye message on exit or EOF. */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define BUFFER_SIZE 1024

static const char WELCOME_MESSAGE[] =
    "Welcome to ENSEA Shell.\n"
    "To exit, type 'exit'.\n";

static const char PROMPT[] = "enseash % ";
static const char EXIT_COMMAND[] = "exit";
static const char GOODBYE_MESSAGE[] = "Bye bye...\n";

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

        /* Prevent an infinite loop if no bytes can be written. */
        if (result == 0) {
            errno = EIO;
            return -1;
        }

        written += (size_t) result;
    }

    return 0;
}

/* Exclude the terminating null byte when writing string constants. */
static int display_welcome(void)
{
    return write_all(STDOUT_FILENO, WELCOME_MESSAGE,
                     sizeof(WELCOME_MESSAGE) - 1);
}

static int display_prompt(void)
{
    return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
}

/* Shared shutdown message for the exit command and end-of-file. */
static int display_goodbye(void)
{
    return write_all(STDOUT_FILENO, GOODBYE_MESSAGE,
                     sizeof(GOODBYE_MESSAGE) - 1);
}

/* Read input and remove a trailing newline.
 * Returns 1 on success, 0 on EOF, or -1 on error.
 * This retains Q2's assumption of short interactive input lines. */
static int read_command(char *buffer, size_t size)
{
    ssize_t bytes_read;

    while (1) {
        /* Reserve space for the null character required by C strings. */
        bytes_read = read(STDIN_FILENO, buffer, size - 1);

        if (bytes_read < 0) {
            if (errno == EINTR) {
                continue;
            }

            return -1;
        }

        break;
    }

    /* Ctrl+D on an empty terminal line makes read return zero. */
    if (bytes_read == 0) {
        return 0;
    }

    buffer[bytes_read] = '\0';

    /* Remove Enter's newline before comparing or executing the command. */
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

/* Execute an external command in a child, then wait in the parent.
 * Returns -1 on a process-management error, otherwise 0. */
static int execute_command(const char *command)
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return -1;
    }

    /* The child executes the requested program while the parent stays alive. */
    if (pid == 0) {
        execlp(command, command, (char *) NULL);

        /* Successful execution replaces the process and never returns here. */
        perror(command);
        exit(EXIT_FAILURE);
    }

    int status = 0;

    /* Retry if a signal interrupts the parent's wait. */
    while (wait(&status) == -1) {
        if (errno != EINTR) {
            perror("wait");
            return -1;
        }
    }

    return 0;
}

/* Keep the Q2 loop and add a parent-side built-in exit command. */
int main(void)
{
    char command[BUFFER_SIZE];

    if (display_welcome() == -1) {
        perror("Welcome message");
        return EXIT_FAILURE;
    }

    while (1) {
        int read_status;

        if (display_prompt() == -1) {
            perror("Prompt");
            return EXIT_FAILURE;
        }

        read_status = read_command(command, sizeof(command));

        if (read_status == -1) {
            perror("read");
            return EXIT_FAILURE;
        }

        /* EOF follows the same normal shutdown path as the exit command. */
        if (read_status == 0) {
            break;
        }

        if (command[0] == '\0') {
            continue;
        }

        /* Handle exit before fork: the parent shell itself must terminate. */
        if (is_exit_command(command)) {
            break;
        }

        if (execute_command(command) == -1) {
            return EXIT_FAILURE;
        }
    }

    /* Both normal exit paths reach a single goodbye message. */
    if (display_goodbye() == -1) {
        perror("Goodbye message");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}