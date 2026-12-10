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

static int display_goodbye(void)
{
    return write_all(STDOUT_FILENO, GOODBYE_MESSAGE,
                     sizeof(GOODBYE_MESSAGE) - 1);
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

/* Fork a child process to execute a simple command without arguments. */
static int execute_command(const char *command)
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return -1;
    }

    if (pid == 0) {
        execlp(command, command, (char *) NULL);
        perror(command);
        exit(EXIT_FAILURE);
    }

    int status = 0;

    while (wait(&status) == -1) {
        if (errno != EINTR) {
            perror("wait");
            return -1;
        }
    }

    return 0;
}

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

        if (read_status == 0) {
            break;
        }

        /* Ignore empty lines when pressing Enter directly. */
        if (command[0] == '\0') {
            continue;
        }

        /* Exit must be handled by the shell before creating a child. */
        if (is_exit_command(command)) {
            break;
        }

        if (execute_command(command) == -1) {
            return EXIT_FAILURE;
        }
    }

    if (display_goodbye() == -1) {
        perror("Goodbye message");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}