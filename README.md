# TP_ProgSys

ENSEA system programming lab: development of a minimal Unix shell named `enseash`.

## Project Organization

The lab is completed in pairs using a shared public GitHub repository:

https://github.com/sudest114/TP_ProgSys

Each question has a separate C source file that preserves the implementation at that stage.

Before starting a new question, the source file from the previous question is copied and renamed. The new file is then extended with the requested functionality, while the previous version is preserved.

Each version includes the features from previous questions and the functionality introduced by the current question. Features from later questions are added to subsequent files.

Changes are recorded in Git commits and shared through the common repository.

## Development Environment — SACHAU's Computer

### 1. Linux Virtual Machine and Network Configuration

- **Target system:** A Linux virtual machine (`StudentLab` running in VirtualBox), providing the environment required to compile C programs and use Unix system calls.
- **SSH access:** The OpenSSH service is enabled inside the virtual machine:

  ```bash
  sudo systemctl enable --now ssh
  ```

- **Port forwarding:** VirtualBox uses NAT networking with the following forwarding rule:

  | Setting | Value |
  | --- | --- |
  | Protocol | TCP |
  | Host address | `127.0.0.1` |
  | Host port | `2222` |
  | Guest port | `22` |

### 2. Code Editor — Visual Studio Code

- **Remote editing:** Visual Studio Code runs on Windows with the **SSH FS** extension. This provides access to the virtual machine's `/home/ensea` directory and saves changes to the remote files.
- **Compilation and execution:** Commands are run in the VS Code integrated terminal, connected to the virtual machine through SSH:

  ```bash
  ssh -p 2222 ensea@127.0.0.1
  ```

### 3. Git and GitHub Configuration

An Ed25519 SSH key pair was generated inside the virtual machine using `ssh-keygen`. The private key was loaded into `ssh-agent`, and the public key was added to GitHub.

The shared repository is accessed through SSH:

```text
git@github.com:sudest114/TP_ProgSys.git
```

## Development Environment — LAHRECH's Computer

### 1. Linux Environment — Ubuntu on WSL

- **Host system:** Windows 11 Pro.
- **Linux environment:** Ubuntu installed through Windows Subsystem for Linux (WSL), providing the environment used to compile and run `enseash`.

  Installation was performed from an administrator PowerShell terminal:

  ```powershell
  wsl --install -d Ubuntu
  ```

- **Linux user:** A local account named `pc` was created during Ubuntu setup.
- **Development tools:** GCC, Make, Git, the OpenSSH client, and development manual pages were installed inside Ubuntu:

  ```bash
  sudo apt update
  sudo apt install build-essential git openssh-client manpages-dev
  ```

  The installed tools were checked using:

  ```bash
  gcc --version
  make --version
  git --version
  ```

### 2. Code Editor — Visual Studio Code

- **WSL integration:** Visual Studio Code runs on Windows with Microsoft's **WSL** extension. The project is opened in a window connected to Ubuntu.
- **Project location:** The repository is stored in the Linux filesystem:

  ```text
  /home/pc/projects/TP_ProgSys
  ```

- **Opening the project:** The following commands are run from Ubuntu:

  ```bash
  cd ~/projects/TP_ProgSys
  code .
  ```

- **Compilation and execution:** The VS Code integrated terminal runs Bash inside Ubuntu. Compilation, program execution, and Git commands are performed in this terminal.

### 3. Git and GitHub Configuration

- **Git identity:** The author name and email address were configured inside Ubuntu to identify contributions.
- **SSH authentication:** An Ed25519 SSH key pair was generated inside Ubuntu. The private key was loaded into `ssh-agent`, and the public key was added to the `LahrechIyad` GitHub account.
- **Connection test:** Authentication was verified using:

  ```bash
  ssh -T git@github.com
  ```

- **Shared repository:** After accepting the collaboration invitation, the repository was cloned through SSH:

  ```bash
  mkdir -p ~/projects
  cd ~/projects
  git clone git@github.com:sudest114/TP_ProgSys.git
  ```

## Collaboration Workflow

Before editing, team members retrieve the latest shared changes and coordinate which files they will modify.

After implementing and testing a change:

1. Save the modified files.
2. Review the changes with `git diff`.
3. Stage the relevant files with `git add`.
4. Record the changes with `git commit`.
5. Integrate any new remote commits before pushing.
6. Share the local commits with `git push`.

If a conflict occurs, it must be resolved before continuing synchronization.

Source files and documentation are versioned. The local executable `/enseash` is excluded through `.gitignore` and rebuilt from the selected source file.

## Question 1 — Welcome Message and Prompt

### Objective

Display a welcome message followed by the `enseash % ` prompt.

### Implementation

Output uses the `write` system call.

The reusable `write_all` function handles partial writes and retries calls interrupted by a signal. Other write errors are reported with `perror`, and the program exits with `EXIT_FAILURE`.

The code is divided into separate functions:

| Function | Role |
| --- | --- |
| `write_all` | Write the entire buffer, handling partial writes and interruptions |
| `display_welcome` | Display the welcome message |
| `display_prompt` | Display the shell prompt |
| `main` | Call the display functions and check their return values |

Messages are stored in named constants. Their lengths are calculated using `sizeof(...) - 1` to exclude the terminating null character.

### Validation

The initial implementation was compiled successfully using:

```bash
gcc -Wall -Wextra -Werror -std=c11 q1_enseash.c -o enseash
```

The welcome message and prompt were checked in the terminal:

```text
Welcome to ENSEA Shell.
To exit, type 'exit'.
enseash %
```

### Scope of This Version

The Question 1 version terminates immediately after displaying the prompt. The parent shell's prompt may therefore appear directly after `enseash % ` on the same line.

## Question 2 — Simple Command Execution (REPL)

### Objective

Implement an interactive Read-Eval-Print Loop (REPL) that reads a simple command without arguments, executes it in a child process, waits for its completion, and displays the `enseash % ` prompt again.

### Implementation

Input is read from `STDIN_FILENO` using the `read` system call, retrying if interrupted by a signal (`EINTR`). The trailing newline character (`\n`) is stripped and replaced with a null terminator (`\0`) before execution. Empty lines (pressing `Enter` directly) are ignored so the prompt is simply redisplayed.

Command execution relies on `fork`, `execlp`, and `wait`:
* The parent process calls `fork()` to create a child process and waits for it to finish with `wait()`.
* The child process replaces its image using `execlp()`. If `execlp()` fails (for instance, when an unknown command is entered), the child prints an error message with `perror()` and immediately exits with `EXIT_FAILURE` to avoid duplicating the shell loop.

The code is divided into separate functions:

| Function | Role |
| --- | --- |
| `write_all` | Write the entire buffer, handling partial writes and interruptions |
| `display_welcome` | Display the welcome message |
| `display_prompt` | Display the shell prompt |
| `read_command` | Read a line from standard input, handle `EOF` and `EINTR`, and strip `\n` |
| `execute_command` | Fork a child process, execute the command with `execlp`, and wait for completion |
| `main` | Display the welcome message and run the main REPL loop with error checks |

Buffer sizing and fixed texts are stored in named constants (`BUFFER_SIZE` set to `1024`, `WELCOME_MESSAGE`, and `PROMPT`).

### Validation

The Question 2 implementation was compiled without warnings using:

```bash
gcc -Wall -Wextra -Werror -std=c11 q2_enseash.c -o enseash
```

Valid commands (`ls`, `pwd`, `date`), empty inputs, and nonexistent commands (`abc`) were verified in the terminal:

```text
Welcome to ENSEA Shell.
To exit, type 'exit'.
enseash % ls
enseash  q1_enseash.c  q2_enseash.c  README.md
enseash % pwd
/home/ensea/TP_ProgSys
enseash % date
jeudi 10 décembre 2026, 10:27:14 (UTC+0100)
enseash % 
enseash % abc
abc: No such file or directory
enseash % 
```

### Scope of This Version

This version executes single-word commands without arguments and handles empty inputs and unknown commands cleanly.

## Question 3 — Exiting the Shell

### Objective

Allow the user to exit the shell by entering `exit` or by pressing
Ctrl+D on an empty input line. Display `Bye bye...` before terminating.

### Implementation

The implementation extends Question 2 in `q3_enseash.c`.

Two named constants define the exit command and the goodbye message:
`EXIT_COMMAND` and `GOODBYE_MESSAGE`.

The `is_exit_command` function uses `strncmp` to compare the input with
`exit`. The comparison includes the terminating null byte, preventing
commands such as `exit123` from being mistaken for `exit`.

The exit command is handled directly by the parent shell before calling
`execute_command`. No child process is created for this built-in command.

When `read` returns zero, `read_command` reports end-of-file, causing
the main loop to stop. In an interactive terminal, pressing Ctrl+D
on an empty line produces this behavior.

Both normal exit paths leave the loop and call `display_goodbye`.
This function uses `write_all`, and its return value is checked.
The program returns `EXIT_SUCCESS` if the goodbye message is written
successfully.

### Build and Run

```bash
gcc -Wall -Wextra -Werror -std=c11 q3_enseash.c -o enseash
./enseash
```

### Validation

The program compiled successfully with warnings treated as errors.

The following interactive tests were performed:

| Test | Observed result |
| --- | --- |
| Enter `exit` | Displays `Bye bye...` and returns to the parent shell |
| Press Ctrl+D on an empty line | Displays `Bye bye...` and returns to the parent shell |

Example:

```text
enseash % exit
Bye bye...
```

### Scope

This version retains the simple command execution and input-reading
behavior of Question 2. It does not add argument parsing, execution
status reporting, or execution time measurements.

## Question 4 — Exit Status and Termination Signals

### Objective

Display the termination result of the previous command in the prompt:

- `enseash [exit:N] % ` for a normal termination.
- `enseash [sign:N] % ` for a termination caused by a signal.

The first prompt remains `enseash % ` because no command has run yet.

### Implementation

The implementation extends Question 3 in `q4_enseash.c`.

A `command_result` structure stores the termination status and a flag
indicating whether a previous result is available.

After `fork`, the parent calls `waitpid` to wait for the specific child.
Interrupted waits are retried. Once the child has terminated, its status
is saved and used to construct the next prompt.

The status returned by `waitpid` is decoded using the following macros:

| Macro | Purpose |
| --- | --- |
| `WIFEXITED(status)` | Check whether the child terminated normally |
| `WEXITSTATUS(status)` | Extract its exit code after normal termination |
| `WIFSIGNALED(status)` | Check whether a signal terminated the child |
| `WTERMSIG(status)` | Extract the terminating signal number |

The raw wait status is not displayed directly. Each value is extracted
only after checking the corresponding termination condition.

The `display_prompt` function selects the appropriate prefix and value.
The `write_unsigned` helper converts the numeric value into decimal
digits. Output uses `write_all`, without `printf`.

An empty input line preserves the previous command's status.

If `execlp` fails, the child reports the error and terminates with
`_exit(EXIT_FAILURE)`. In the tested Linux environment, this produces
an exit code of `1`.

The exit command and end-of-file handling from Question 3 are preserved.

### Build and Run

```bash
gcc -Wall -Wextra -Werror -std=c11 q4_enseash.c -o enseash
./enseash
```

### Validation

Compilation succeeded with warnings treated as errors.

The following tests were performed interactively:

| Test | Observed result |
| --- | --- |
| Start the shell | `enseash % ` |
| Enter `true` | `enseash [exit:0] % ` |
| Enter `false` | `enseash [exit:1] % ` |
| Enter `commande_inexistante` | Error message followed by `enseash [exit:1] % ` |
| Terminate the child `cat` process with SIGKILL | `enseash [sign:9] % ` |

Example session:

```text
enseash % true
enseash [exit:0] % false
enseash [exit:1] % commande_inexistante
commande_inexistante: No such file or directory
enseash [exit:1] % cat
enseash [sign:9] %
```

For the signal test, `cat` was started inside the micro-shell. Its PID
and parent PID were identified from a second Linux terminal using:

```bash
ps -u "$USER" -o pid,ppid,comm
```

After confirming that its parent was `enseash`, the child was terminated
from that second terminal using:

```bash
kill -KILL PID
```

Here, `PID` must be replaced with the current PID of the child `cat`
process. The micro-shell remained running and displayed `sign:9`,
corresponding to SIGKILL.

### Scope and Limitations

This version retains the input-reading behavior of Question 2.
Very long input lines and non-interactive input require further handling.

## Question 5 — Command Execution Time Measurement

### Objective

Measure the execution time of each external command in milliseconds and display it alongside the exit code or termination signal in the prompt (`enseash [exit:0|8ms] % ` or `enseash [sign:9|2004ms] % `).

### Implementation

Timing is handled entirely in the parent process using `clock_gettime()` with `CLOCK_MONOTONIC`, which increases steadily and is unaffected by system clock adjustments (such as NTP updates). The feature-test macro `#define _POSIX_C_SOURCE 200809L` is defined before including `<time.h>` so that `clock_gettime`, `CLOCK_MONOTONIC`, and `struct timespec` remain exposed under strict `-std=c11` compilation.

* **Start and end timestamps:** `execute_command()` records `start_time` immediately before `fork()` and `end_time` immediately after `wait()` returns, checking both return values with `perror()`. Measuring in the parent is necessary because `execlp()` replaces the child's code image.
* **Elapsed time calculation:** `compute_elapsed_ms()` computes the difference between `end` and `start`. When `end->tv_nsec < start->tv_nsec`, it borrows `1` second and adds `NS_PER_SECOND` (`1000000000LL`) nanoseconds before converting to milliseconds, preventing rounding errors across second boundaries.
* **Dynamic prompt formatting:** `display_prompt()` formats `enseash [exit:%d|%lldms] % ` or `enseash [sign:%d|%lldms] % ` into a fixed local buffer (`PROMPT_BUFFER_SIZE`) using `snprintf()`, verifies there is no formatting error or truncation (`EOVERFLOW`), and writes the result to `STDOUT_FILENO` via `write_all()`.
* **Child error exit and empty lines:** On `execlp()` failure, the child calls `_exit(EXIT_FAILURE)` instead of `exit()` so inherited buffers are not flushed twice. Empty lines (`Enter`) leave `has_status`, `last_status`, and `last_elapsed_ms` unchanged, preserving the previous command's prompt.

The code is divided into separate functions:

| Function | Role |
| --- | --- |
| `write_all` | Write the entire buffer, handling partial writes and interruptions |
| `display_welcome` | Display the welcome message |
| `display_goodbye` | Display the `Bye bye...` exit message |
| `display_prompt` | Format and display the prompt with status/signal and elapsed time in `ms` |
| `read_command` | Read a line from standard input, handle `EOF` and `EINTR`, and strip `\n` |
| `is_exit_command` | Check whether the entered command matches `"exit"` using `strncmp` |
| `compute_elapsed_ms` | Compute the duration in milliseconds between two `timespec` timestamps |
| `execute_command` | Record start/end times around `fork`/`execlp`/`wait` and return status and duration |
| `main` | Run the REPL loop while tracking `has_status`, `last_status`, and `last_elapsed_ms` |

Time conversion factors, buffer sizes, and fixed strings are stored in named constants (`BUFFER_SIZE`, `PROMPT_BUFFER_SIZE`, `MS_PER_SECOND`, `NS_PER_MS`, `NS_PER_SECOND`, `WELCOME_MESSAGE`, `PROMPT`, `EXIT_COMMAND`, and `GOODBYE_MESSAGE`).

### Validation

The Question 5 implementation was compiled without warnings using:

```bash
gcc -Wall -Wextra -Werror -std=c11 q5_enseash.c -o enseash
```

Fast commands (`ls`, `date`), an empty input (`Enter`), a nonexistent command (`abc`), and a longer-running command (`cat`, ended cleanly via `<Ctrl>+D`) were verified in the terminal:

```text
Welcome to ENSEA Shell.
To exit, type 'exit'.
enseash % ls
enseash  q1_enseash.c  q2_enseash.c  q3_enseash.c  q4_enseash.c  q5_enseash.c  README.md
enseash [exit:0|8ms] % date
jeudi 17 décembre 2026, 08:36:15 (UTC+0100)
enseash [exit:0|6ms] % 
enseash [exit:0|6ms] % abc
abc: No such file or directory
enseash [exit:1|2ms] % cat
enseash [exit:0|7646ms] % 
```

The prompt remains `enseash % ` before the first command, preserves `[exit:0|6ms]` on an empty line, reports `[exit:1|2ms]` when `execlp()` fails, and accurately converts multi-second execution (`7646ms` across second boundaries) to milliseconds.

### Scope of This Version

This version measures total execution time in milliseconds for single-word commands and supports both normal exit status and signal termination formatting in the prompt.

## Question 6 — Commands with Arguments

### Objective

Execute commands with arguments, such as `ls -l`, `hostname -i`,
and `sleep 1`, while preserving the previous command's termination
status and execution time in the prompt.

### Implementation

The implementation extends Question 5 in `q6_enseash.c`.

Following course slides 57–58, command arguments are represented
by an array of pointers terminated by `NULL`.

The `parse_arguments` function splits the input into words separated
by spaces or tabs. It ignores repeated, leading, and trailing
separators.

The input buffer is modified in place: separators are replaced with
null characters, and pointers to the words are stored in the argument
array. No dynamic memory allocation is required.

For example, `ls -l q6_enseash.c` produces:

| Array element | Value |
| --- | --- |
| `arguments[0]` | `"ls"` |
| `arguments[1]` | `"-l"` |
| `arguments[2]` | `"q6_enseash.c"` |
| `arguments[3]` | `NULL` |

The child executes:

```c
execvp(arguments[0], arguments);
```

The `v` indicates that arguments are supplied as a vector.
The `p` indicates that the executable is searched through `PATH`.

The parent uses `waitpid` to wait for the specific child. Its
termination status and elapsed time, measured with `CLOCK_MONOTONIC`,
are displayed in the next prompt.

The argument array accepts up to 64 words, including the program
name. An additional slot is reserved for the terminating null
pointer. Excess arguments are rejected before execution.

Empty input and input containing only separators are ignored.
The built-in `exit` command is handled by the parent and accepts
no arguments.

### Build and Run

```bash
gcc -Wall -Wextra -Werror -std=c11 q6_enseash.c -o enseash
./enseash
```

### Test Procedure and Expected Results

Run each command interactively, one at a time.

| Test | Expected result |
| --- | --- |
| `ls -l` | Display a detailed directory listing |
| `echo hello world` | Display `hello world` |
| `wc -l q6_enseash.c` | Display the source file's line count |
| `hostname -i` | Display the address information returned by hostname |
| `sleep 1` | Wait approximately one second and display a duration near 1000 ms |
| `false` | Display `exit:1` in the next prompt |
| Repeated spaces between arguments | Execute the command successfully |
| Empty or whitespace-only input | Preserve the previous status and time |
| A nonexistent command with arguments | Report an error and return to the prompt |
| `exit` | Display `Bye bye...` and terminate |
| Ctrl+D on an empty line | Display `Bye bye...` and terminate |

### Scope and Limitations

This version supports arguments separated by spaces and tabs.
Quotes, escaping, wildcard expansion, and variable expansion are
not interpreted.

Redirections, pipes, and background execution belong to later
questions.

The input-reading function is inherited from Question 5.
Very long lines and non-interactive input containing multiple
commands require further handling.

### Observed Validation Results

Compilation succeeded with `-Wall -Wextra -Werror -std=c11`.

Commands with arguments (`ls -l`, `echo hello world`,
`wc -l q6_enseash.c`, and `hostname -i`) executed successfully.

`sleep 1` produced a measured duration of 1003 ms.
`false` produced an exit code of 1.
An empty input line preserved the previous status and duration.
The `exit` command displayed `Bye bye...` and returned to Bash.
## Question 7 — Input and Output Redirections

### Objective

Support standard input redirection with `<` and standard output
redirection with `>`, while preserving arguments, termination status,
and execution time.

### Implementation

The implementation extends Question 6 in `q7_enseash.c`.

The parser separates ordinary arguments from redirection operators
and filenames. Only the executable name and its arguments are passed
to `execvp`. Operators are recognized with or without surrounding spaces.

Redirections are applied in the child process before execution:

- Input files are opened with `O_RDONLY`.
- Output files are opened with `O_WRONLY | O_CREAT | O_TRUNC`.
- `dup2` connects the opened file to `STDIN_FILENO` or `STDOUT_FILENO`.
- The additional file descriptor is closed after duplication.

The parent retains its terminal descriptors, so prompts remain visible.
Standard error is not redirected.

Opening, duplication, and closing errors are checked. A redirection
failure prevents execution and terminates the child with `EXIT_FAILURE`.

The parser rejects missing filenames, repeated redirections for the
same stream, and redirections without a command.

Input is read one line at a time. Oversized lines are discarded and
rejected rather than executed as separate fragments.

### Build and Run

```bash
gcc -Wall -Wextra -Werror -std=c11 q7_enseash.c -o enseash
./enseash
```

### Observed Validation Results

| Test | Observed result |
| --- | --- |
| `ls > filelist.txt` | Directory listing written to the file |
| `cat filelist.txt` | File contents displayed |
| `wc -l < filelist.txt` | Displayed 10 for the listing generated during the test |
| `echo hello world > message.txt` | Message written to the file |
| `cat < message.txt` | Displayed `hello world` |
| `wc -l < message.txt > count.txt` | Result written to `count.txt` |
| `cat count.txt` | Displayed `1` |
| `echo test>message.txt` | Redirection without spaces accepted |
| `cat message.txt` | Displayed `test`, confirming truncation |
| Input from a nonexistent file | Error reported and `exit:1` displayed |
| `ls >` | Syntax error reported; shell remained running |
| `exit` | Goodbye message displayed and shell terminated |

### Scope

This version accepts one input and one output redirection per command.
Quotes, append redirection, pipes, and background execution are not
interpreted. No custom SIGINT handling is installed.
