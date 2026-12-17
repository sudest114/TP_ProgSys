/* q2_enseash.c - Read and execute commands without arguments. */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

/* Reserve a fixed-size buffer for the command entered by the user. */
#define BUFFER_SIZE 1024

static const char WELCOME_MESSAGE[] =
    "Welcome to ENSEA Shell.\n"
    "To exit, type 'exit'.\n";

static const char PROMPT[] = "enseash % ";

/* Write the whole buffer, handling partial and interrupted writes.
 * Returns 0 on success or -1 on error, with errno set. */
static int write_all(int fd, const char *buffer, size_t length)
{
    size_t written = 0;

    while (written < length) {
        ssize_t result = write(fd, buffer + written, length - written);

        if (result < 0) {
            /* Retry when a signal interrupts the system call. */
            if (errno == EINTR) {
                continue;
            }

            return -1;
        }

        /* Prevent an infinite loop if no progress is made. */
        if (result == 0) {
            errno = EIO;
            return -1;
        }

        written += (size_t) result;
    }

    return 0;
}

/* String lengths exclude their terminating null characters. */
static int display_welcome(void)
{
    return write_all(STDOUT_FILENO, WELCOME_MESSAGE,
                     sizeof(WELCOME_MESSAGE) - 1);
}

static int display_prompt(void)
{
    return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
}

/* Read input and remove a trailing newline.
 * Returns 1 on success, 0 on EOF, or -1 on error.
 * One read is suitable for short interactive lines, but does not guarantee
 * one complete line for long input or input received through a pipe. */
static int read_command(char *buffer, size_t size)
{
    ssize_t bytes_read;

    while (1) {
        /* Reserve one byte because read does not append a null character. */
        bytes_read = read(STDIN_FILENO, buffer, size - 1);

        if (bytes_read < 0) {
            if (errno == EINTR) {
                continue;
            }

            return -1;
        }

        break;
    }

    /* No bytes read means that the input has reached end-of-file. */
    if (bytes_read == 0) {
        return 0;
    }

    buffer[bytes_read] = '\0';

    /* The newline entered at the terminal is not part of the program name. */
    if (buffer[bytes_read - 1] == '\n') {
        buffer[bytes_read - 1] = '\0';
    }

    return 1;
}

/* Create a child for a command without arguments.
 * Returns 0 after waiting successfully, even if the command itself failed;
 * returns -1 if fork or wait fails. */
static int execute_command(const char *command)
{
    pid_t pid = fork();

    /* A negative return value means that no child was created. */
    if (pid < 0) {
        perror("fork");
        return -1;
    }

    /* Only the child replaces its program; the parent remains the shell. */
    if (pid == 0) {
        /* Search PATH for command. The second command supplies argv[0],
         * and the null pointer terminates the argument list. */
        execlp(command, command, (char *) NULL);

        /* Reached only if execution failed. */
        perror(command);
        exit(EXIT_FAILURE);
    }

    /* The parent waits before allowing another command to be entered.
     * The status is collected but is not displayed at this stage. */
    int status = 0;

    while (wait(&status) == -1) {
        if (errno != EINTR) {
            perror("wait");
            return -1;
        }
    }

    return 0;
}

/* Repeat prompt, input, execution, and waiting until EOF or an error. */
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

        /* End-of-file stops the loop instead of repeatedly reading zero. */
        if (read_status == 0) {
            break;
        }

        /* An empty line is not an executable name. */
        if (command[0] == '\0') {
            continue;
        }

        if (execute_command(command) == -1) {
            return EXIT_FAILURE;
        }
    }

    return EXIT_SUCCESS;
}