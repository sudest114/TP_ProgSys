/* q7_enseash.c - ENSEA Shell (Q7): execute commands with arguments,
 * input/output redirections, termination status, and elapsed time.
 *
 * Supported operators:
 *   < filename : redirect standard input
 *   > filename : redirect standard output, creating or truncating the file
 *
 * Quotes, pipes, append redirection, and background execution are not
 * interpreted in this version. */

/* Expose POSIX interfaces such as clock_gettime under -std=c11. */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define BUFFER_SIZE 1024
#define PROMPT_BUFFER_SIZE 128

/* Includes the program name; one extra array slot is reserved for NULL. */
#define MAX_ARGUMENTS 64

#define MS_PER_SECOND 1000LL
#define NS_PER_MS 1000000LL
#define NS_PER_SECOND 1000000000LL

/* Request rw-r--r-- for a new file; the process umask may restrict this. */
#define OUTPUT_FILE_MODE \
    (S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH)

static const char WELCOME_MESSAGE[] =
    "Welcome to ENSEA Shell.\n"
    "To exit, type 'exit'.\n";

static const char PROMPT[] = "enseash % ";
static const char EXIT_COMMAND[] = "exit";
static const char GOODBYE_MESSAGE[] = "Bye bye...\n";

enum read_result {
    READ_ERROR = -1,
    READ_EOF,
    READ_OK,
    READ_TOO_LONG
};

enum token_type {
    TOKEN_END,
    TOKEN_WORD,
    TOKEN_INPUT,
    TOKEN_OUTPUT
};

/* Track the input position and an operator found immediately after a word. */
struct lexer {
    char *cursor;
    enum token_type pending;
};

/* Redirection filenames are stored separately from the executable's argv.
 * All string pointers refer to the current input buffer. */
struct shell_command {
    char *arguments[MAX_ARGUMENTS + 1];
    const char *input_file;
    const char *output_file;
};

/* Write the entire buffer, handling partial and interrupted writes.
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

        /* Prevent an infinite loop if the write makes no progress. */
        if (result == 0) {
            errno = EIO;
            return -1;
        }

        written += (size_t) result;
    }

    return 0;
}

/* Exclude terminating null bytes when writing string constants. */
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

/* Format the prompt in memory, then display it through write_all. */
static int display_prompt(int has_status, int status, long long elapsed_ms)
{
    char prompt[PROMPT_BUFFER_SIZE];
    int length;

    if (!has_status) {
        return write_all(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);
    }

    /* Decode the status only after identifying how the child terminated. */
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

    /* Reject formatting errors and truncated prompts. */
    if (length < 0 || (size_t) length >= sizeof(prompt)) {
        errno = EOVERFLOW;
        return -1;
    }

    return write_all(STDOUT_FILENO, prompt, (size_t) length);
}

/* Read exactly one input line without consuming subsequent commands.
 * Excess characters are discarded until newline or EOF so that an
 * oversized command is rejected instead of executed in separate pieces. */
static enum read_result read_command(char *buffer, size_t capacity)
{
    size_t length = 0;
    int too_long = 0;

    while (1) {
        char character;
        ssize_t result = read(STDIN_FILENO, &character, sizeof(character));

        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }

            return READ_ERROR;
        }

        if (result == 0) {
            if (length == 0 && !too_long) {
                return READ_EOF;
            }

            /* Process a final line even if it has no trailing newline. */
            break;
        }

        if (character == '\n') {
            break;
        }

        /* Reserve one byte for the terminating null character. */
        if (length < capacity - 1) {
            buffer[length++] = character;
        } else {
            too_long = 1;
        }
    }

    buffer[length] = '\0';

    if (too_long) {
        errno = E2BIG;
        return READ_TOO_LONG;
    }

    return READ_OK;
}

static int is_separator(char character)
{
    return character == ' ' || character == '\t';
}

static int is_exit_command(const char *command)
{
    /* Include the null byte so that exit123 does not match exit. */
    return strncmp(command, EXIT_COMMAND, sizeof(EXIT_COMMAND)) == 0;
}

/* Return the next word or redirection operator.
 * Words are terminated in place and returned through word.
 * A pending operator allows forms such as ls>file without extra spaces. */
static enum token_type next_token(struct lexer *lexer, char **word)
{
    *word = NULL;

    if (lexer->pending != TOKEN_END) {
        enum token_type token = lexer->pending;

        lexer->pending = TOKEN_END;
        return token;
    }

    while (is_separator(*lexer->cursor)) {
        lexer->cursor++;
    }

    if (*lexer->cursor == '\0') {
        return TOKEN_END;
    }

    if (*lexer->cursor == '<') {
        lexer->cursor++;
        return TOKEN_INPUT;
    }

    if (*lexer->cursor == '>') {
        lexer->cursor++;
        return TOKEN_OUTPUT;
    }

    *word = lexer->cursor;

    while (*lexer->cursor != '\0'
           && !is_separator(*lexer->cursor)
           && *lexer->cursor != '<'
           && *lexer->cursor != '>') {
        lexer->cursor++;
    }

    if (*lexer->cursor != '\0') {
        char delimiter = *lexer->cursor;

        /* Terminate the word without losing an adjacent operator. */
        *lexer->cursor = '\0';
        lexer->cursor++;

        if (delimiter == '<') {
            lexer->pending = TOKEN_INPUT;
        } else if (delimiter == '>') {
            lexer->pending = TOKEN_OUTPUT;
        }
    }

    return TOKEN_WORD;
}

/* Build argv and extract optional input/output filenames.
 * Operators and their filenames are not passed to the executed program.
 * Returns 0 on success or -1 after reporting invalid syntax. */
static int parse_command(char *buffer, struct shell_command *command)
{
    struct lexer lexer = {buffer, TOKEN_END};
    size_t argument_count = 0;
    enum token_type token;
    char *word;

    /* Reset redirections for every new command. */
    command->input_file = NULL;
    command->output_file = NULL;
    command->arguments[0] = NULL;

    while ((token = next_token(&lexer, &word)) != TOKEN_END) {
        if (token == TOKEN_WORD) {
            if (argument_count >= MAX_ARGUMENTS) {
                errno = E2BIG;
                perror("Too many arguments");
                return -1;
            }

            command->arguments[argument_count++] = word;
        } else {
            const char **destination;

            if (token == TOKEN_INPUT) {
                destination = &command->input_file;
            } else {
                destination = &command->output_file;
            }

            /* Every redirection operator must be followed by a filename.
             * This also rejects unsupported forms such as >>. */
            if (next_token(&lexer, &word) != TOKEN_WORD) {
                errno = EINVAL;
                perror("Missing redirection filename");
                return -1;
            }

            /* This version accepts one redirection per standard stream. */
            if (*destination != NULL) {
                errno = EINVAL;
                perror("Repeated redirection");
                return -1;
            }

            *destination = word;
        }
    }

    /* execvp requires a null-terminated array of argument pointers. */
    command->arguments[argument_count] = NULL;

    if (argument_count == 0
        && (command->input_file != NULL || command->output_file != NULL)) {
        errno = EINVAL;
        perror("Missing command");
        return -1;
    }

    return 0;
}

/* Open a file and connect it to the requested standard descriptor.
 * Called only in the child so the parent's terminal is unaffected. */
static int redirect_file(const char *path, int target,
                         int flags, mode_t mode)
{
    int fd = open(path, flags, mode);

    if (fd == -1) {
        perror(path);
        return -1;
    }

    /* open may already return the target descriptor if it was closed.
     * In that case, leave it open and avoid closing the redirected stream. */
    if (fd == target) {
        return 0;
    }

    /* dup2 makes target refer to the opened file, replacing its old binding. */
    if (dup2(fd, target) == -1) {
        perror("dup2");

        if (close(fd) == -1) {
            perror("close");
        }

        return -1;
    }

    /* The standard descriptor now holds the reference needed by execvp. */
    if (close(fd) == -1) {
        perror("close");
        return -1;
    }

    return 0;
}

/* Apply input first, then output. An opening or duplication error prevents
 * execution of the external command. Standard error remains on the terminal. */
static int apply_redirections(const struct shell_command *command)
{
    if (command->input_file != NULL) {
        if (redirect_file(command->input_file, STDIN_FILENO,
                          O_RDONLY, 0) == -1) {
            return -1;
        }
    }

    if (command->output_file != NULL) {
        if (redirect_file(command->output_file, STDOUT_FILENO,
                          O_WRONLY | O_CREAT | O_TRUNC,
                          OUTPUT_FILE_MODE) == -1) {
            return -1;
        }
    }

    return 0;
}

/* Convert the difference between monotonic timestamps to milliseconds. */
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

/* Run the command in a child and return its status and elapsed time.
 * The measured duration includes process creation and redirection setup. */
static int execute_command(const struct shell_command *command,
                           int *status, long long *elapsed_ms)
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
        /* Only the child changes its standard descriptors. */
        if (apply_redirections(command) == -1) {
            _exit(EXIT_FAILURE);
        }

        /* The new program inherits the redirected descriptors. */
        execvp(command->arguments[0], command->arguments);

        /* Reached only if execvp failed. */
        perror(command->arguments[0]);
        _exit(EXIT_FAILURE);
    }

    /* Wait for this specific child and retry interrupted waits. */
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
    char buffer[BUFFER_SIZE];
    struct shell_command command;

    int has_status = 0;
    int last_status = 0;
    long long last_elapsed_ms = 0;

    if (display_welcome() == -1) {
        perror("Welcome message");
        return EXIT_FAILURE;
    }

    while (1) {
        enum read_result result;

        if (display_prompt(has_status, last_status, last_elapsed_ms) == -1) {
            perror("Prompt");
            return EXIT_FAILURE;
        }

        result = read_command(buffer, sizeof(buffer));

        if (result == READ_ERROR) {
            perror("read");
            return EXIT_FAILURE;
        }

        if (result == READ_EOF) {
            break;
        }

        if (result == READ_TOO_LONG) {
            perror("Command too long");
            continue;
        }

        /* Invalid syntax is reported before any file is opened. */
        if (parse_command(buffer, &command) == -1) {
            continue;
        }

        /* Empty or whitespace-only input preserves the previous result. */
        if (command.arguments[0] == NULL) {
            continue;
        }

        /* Keep exit as a parent-side built-in without arguments or
         * redirections, rather than silently ignoring extra input. */
        if (is_exit_command(command.arguments[0])) {
            if (command.arguments[1] != NULL
                || command.input_file != NULL
                || command.output_file != NULL) {
                errno = EINVAL;
                perror("exit accepts no arguments or redirections");
                continue;
            }

            break;
        }

        if (execute_command(&command, &last_status,
                            &last_elapsed_ms) == -1) {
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