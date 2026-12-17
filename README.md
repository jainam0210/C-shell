# C-shell — a custom Unix shell in C

A modular shell developed during the **Monsoon 2025 semester at IIIT Hyderabad**. It demonstrates systems programming through command parsing, process creation, file descriptor management, pipelines, signals and basic job control.

The project implements a verified subset of Unix shell functionality; it does not claim POSIX shell compliance. The learning objective is to connect command-line behavior to operating system mechanisms: how a parent shell launches children, connects their standard streams, waits for foreground work and tracks background processes.

## Features and commands

- External programs resolved through `execvp()` and `PATH`.
- Sequential command groups with `;`, and background groups with `&`.
- External-command pipelines with `|`, including multiple stages.
- File input `<`, output/truncation `>` and append `>>` redirection.
- Seven built-ins for navigation, directory listing, history and job management.
- Foreground process groups, signal forwarding and basic terminal handoff.
- Persistent command history and background completion notifications.

| Built-in | Implemented behavior |
| --- | --- |
| `hop [path ...]` | Changes the shell's working directory. Processes multiple paths in order; supports `.`, `..`, `-` (previous directory), and the exact token `~`. With no arguments, returns to the shell's startup directory. |
| `reveal [-a] [-l] [directory]` | Lists names sorted with `strcmp()`. `-a` includes hidden entries; `-l` prints one name per line, **not** file metadata. Flags may be combined. Accepts at most one directory, including `~` or `-`. |
| `log` | Prints stored commands from oldest to newest. |
| `log purge` | Clears in-memory history and removes the history file; normal shell exit writes an empty file. |
| `log execute N` | Replays the Nth most recent entry, indexed from 1, without adding it again. |
| `activities` | Lists tracked jobs sorted by command text, showing process group ID and `Running`/`Stopped` state. This is job monitoring, not system-wide process inspection. |
| `ping PID SIGNAL` | Sends `SIGNAL % 32` using `kill()`. Requires decimal digits; the confirmation prints the original signal number. |
| `fg [JID]` | Gives a tracked job the terminal, resumes stopped members, and waits until the pipeline finishes or all remaining members stop. Defaults to the most recently tracked job. |
| `bg [JID]` | Resumes a stopped job using `SIGCONT`, without terminal handoff. Defaults to the most recently tracked job. |

`fg`/`bg` take numeric **job IDs**, not `%1` syntax or PIDs. Background launch prints `[JID] PGID`; `activities` displays PGIDs. There is no `exit` built-in: send EOF with Ctrl-D on an empty input line.

## Architecture and repository structure

```text
Makefile                 Existing C99 build rules
include/                 Module interfaces and shared command/job types
src/main.c               Startup, input loop, command assembly, built-in dispatch
src/parser.c             Lexical validation and recursive-descent grammar
src/executor.c           External processes, pipelines and file redirection
src/intrinsics.c         Built-ins, navigation state and persistent history
src/jobs.c               Job table, status polling, fg/bg and exit-time signals
src/prompt.c             Username/hostname/path prompt
tests/test_shell.sh      Lightweight isolated regression suite
```

Each source module has a corresponding header (`main.c` exposes `process_line()` through `include/shell.h`). `executor.h` defines `Command`, containing arguments, input/output filename arrays and an append flag. `jobs.h` defines `Job`, holding a PGID, command string, state and monotonically increasing job ID.

```mermaid
flowchart TD
    A[Poll background statuses and display prompt] --> B[Read line with getline]
    B --> C[Record eligible history entry]
    C --> D[Validate grammar in parser.c]
    D --> E[Split groups, pipelines and arguments in main.c]
    E --> F{First command is a built-in?}
    F -->|Yes| G[Execute in parent and restore redirected descriptors]
    F -->|No| H[Create pipes and fork each external stage]
    H --> I[Child: set process group, dup2, close, execvp]
    H --> J{Background?}
    J -->|Yes| K[Register job and return]
    J -->|No| L[waitpid for children and restore terminal]
    G --> A
    K --> A
    L --> A
```

### Parsing and built-in dispatch

`parser.c` recognizes names and the operators `|`, `&`, `;`, `<`, `>` and `>>`. Its recursive-descent validator requires a command name first, a filename after each redirection, and a command after each pipe. Empty input is accepted. A final `&` is accepted; a final `;` is rejected. `&&` and `||` are rejected.

The validator and command builder both use the lexer in `parser.c`. It recognizes redirection operators next to names, so `cat<input.txt>output.txt` works like `cat < input.txt > output.txt`. A missing filename or operator sequence such as `>>>` is rejected before execution.

Built-ins execute in the parent so that `hop` and job/history operations update shell state. The dispatcher saves affected descriptors with `fcntl(F_DUPFD_CLOEXEC)`, flushes stdout before changing it and again before restoring it, and closes the backups. It restores descriptors even when redirection setup fails. Built-ins use the last input target and share the external-command output redirection rules. When the first stage is a built-in, subsequent stages are ignored. A built-in name in a later stage goes through external execution. A trailing `&` does not make a built-in asynchronous.

### External execution, pipelines and IPC

For N external stages, `executor.c` creates N−1 data pipes before forking N children. The first child's PID becomes the process group ID, and both parent and child call `setpgid()`. A separate launch pipe holds children until the group and terminal setup is complete. Each child connects pipe ends with `dup2()`, closes the original descriptors, applies file redirection, then calls `execvp()`. Successful `execvp()` replaces the child's process image and preserves its PID.

For example:

```text
cat < input.txt | tr a-z A-Z | wc -c > count.txt

shell parent
  ├─ cat: fd 0 ← input.txt; fd 1 → pipe A write end
  ├─ tr:  fd 0 ← pipe A read end; fd 1 → pipe B write end
  └─ wc:  fd 0 ← pipe B read end; fd 1 → count.txt
      all three children belong to the first child's process group
```

These pipes provide byte-stream inter-process communication. Descriptor 0 is stdin, 1 is stdout and 2 is stderr. File redirection happens after pipe wiring and can override it; stderr is not explicitly redirected. Closing unused pipe ends in both parent and children allows readers to observe EOF once all writers close.

For external commands, all input paths are checked, but only the last supplies stdin. Earlier output paths are created/truncated; the last receives stdout. The single append flag reflects the last output operator. `open()` uses `O_RDONLY` for input and `O_WRONLY | O_CREAT` with `O_TRUNC` or `O_APPEND` for output, requesting mode `0644` subject to the user's umask.

### Process lifecycle, signals and terminal control

The parent hands the terminal to a foreground group with `tcsetpgrp()` before releasing the launch gate. It waits for exit, stop and continuation statuses using `waitpid()` and restores its own terminal ownership when no child is running. A job with stopped members remains tracked. Background execution registers the pipeline and returns to the input loop without handing over the terminal.

The shell forwards `SIGINT` and `SIGTSTP` to its active foreground group using `kill(-pgid, signal)`. Children use default actions for those two signals and for `SIGTTIN` and `SIGTTOU`, which the shell itself ignores. The shell keeps a separate terminal descriptor so built-in input redirection does not interfere with `fg`. Terminal handoff is only attempted when the shell starts with terminal stdin.

`jobs.c` records each stage's PID and state. It polls each live background child with `waitpid(pid, ..., WNOHANG | WUNTRACED | WCONTINUED)` before reading input and when inspecting or selecting jobs. A pipeline reports completion only after all tracked children have been reaped. `activities` reports Running when any child runs and Stopped when all remaining children are stopped. Status collection is synchronous and uses no `SIGCHLD` handler, so a child that exits while the shell waits for input can remain a zombie until the next poll.

On EOF, the shell sends `SIGKILL` to tracked groups, waits for their recorded children, saves history and exits.

### History and terminal prompt

History is loaded from **`$HOME/.my_shell_history`** at startup and saved on normal EOF exit. Loading and insertion both retain at most 15 entries. Insertion suppresses consecutive exact duplicates and excludes lines starting with the byte prefixes `log` or `activities`. History is recorded before validation, so invalid commands may be saved. Replay bypasses history insertion and has a nesting limit to prevent recursive replay from exhausting the stack. New entries are truncated to 4095 bytes.

The prompt is `<username@hostname:path>`. It abbreviates the startup directory and its descendants with `~`; this startup directory is distinct from environment variable `HOME`, which controls history storage. `getlogin_r()`/`gethostname()` supply identity information. If these fail (possible outside a login terminal), the prompt reports an error and the command loop continues. There is no line editor or tab completion.

### Important system calls

| Mechanism | Use in this implementation |
| --- | --- |
| `fork()`, `execvp()` | Create child processes and replace them with external programs. |
| `waitpid()` | Wait for foreground children; poll background exit/stop statuses. `wait()` is not used. |
| `pipe()`, `dup2()`, `close()` | Connect pipeline streams and release unused descriptors. |
| `open()`, `fcntl(F_DUPFD_CLOEXEC)` | Open redirection targets and save descriptors for built-ins and terminal handoff. |
| `signal()`, `kill()` | Install handlers, forward signals, resume and terminate jobs. |
| `setpgid()`, `getpgrp()`, `tcsetpgrp()` | Group pipeline stages and transfer terminal foreground ownership. |
| `chdir()`, `getcwd()` | Maintain and display the shell's current directory. |

Directory enumeration uses `opendir()`/`readdir()`/`closedir()`; history uses standard C file I/O. Together these demonstrate parent-child relationships, process image replacement, descriptor inheritance, IPC, process states and persistent state.

## Build and run

Technology: C99, POSIX/Unix interfaces, GCC and GNU Make. Use Linux with standard command-line utilities and an interactive terminal for job-control exercises. No third-party libraries are required. Tests additionally use Bash and standard utilities including GNU `timeout`, `mktemp`, `cmp`, `grep`, `sleep`, `cat`, `tr`, `echo` and `pwd`.

```bash
make
./shell.out
```

The existing Makefile compiles with `-Wall -Wextra -Werror` and POSIX/XSI feature macros. It places objects in `obj/` and links `shell.out`.

Inside the custom shell (one example per line):

```text
hop src
hop -
reveal -al
echo systems > sample.txt
echo programming >> sample.txt
cat < sample.txt | tr a-z A-Z | wc -c
echo first ; echo second
sleep 5 &
activities
fg 1
log
log execute 1
```

Use an existing job ID for `fg`. These examples may create `sample.txt` and update the history file.

## Automated verification

No pre-existing automated tests, sample test inputs, manual testing instructions or README were found in the supplied repository. Run:

```bash
bash tests/test_shell.sh
```

The script compiles using the unchanged Makefile, overriding only object and executable destinations into a temporary directory. Every case gets an isolated working directory and `HOME`. It checks output and file contents without assuming a particular prompt, uses eight-second shell timeouts with a one-second kill grace period, and removes temporary files on exit. Its signal test targets only a process it created. Background test jobs are short-lived. It prints PASS/FAIL/SKIP and exits nonzero for failures; it does not change implementation code or suppress known failures.

**Verified on Linux:** **30 tests executed, 30 passed, 0 failed**, with 3 additional terminal cases skipped by the Bash suite. A separate build with AddressSanitizer and UndefinedBehaviorSanitizer produced the same results with no reports.

Coverage includes external execution, sequential groups, all seven built-ins, directory navigation, listing flags, input/output/append and multiple-target redirection, two-/three-command pipelines, history retention/persistence/replay/purge, foreground completion, background monitoring/reaping, `fg`, `bg` on a running job, `ping` signal delivery, syntax errors and command/path/argument diagnostics.

Focused regressions check that built-in output reaches the target and streams recover after failure, that adjacent operators work and malformed operators fail, and that a background pipeline remains tracked after its first child exits. The suite also checks excessive stage counts, long paths, out-of-range numeric operands, pipe allocation failure and oversized history files. The original built-in redirection test now passes.

### Manual terminal checks (automated SKIP cases)

1. Run `sleep 30`, press Ctrl-C, and confirm the shell survives and accepts another command. Repeat with Ctrl-Z, then inspect `activities` for a stopped job. Check that an interactive foreground program receives terminal input and the shell regains the terminal afterward.
2. With that stopped job, run `bg JID`, inspect `activities`, then `fg JID` and Ctrl-C to clean up. Use the job ID from the stop/launch message. Verify the resumed process continues without blocking the shell.
3. In a login terminal, inspect the username/hostname prompt and path after `hop`; press Ctrl-D on an empty line to verify logout. Use a temporary `HOME` if you want to avoid changing your usual shell history file.

A separate terminal smoke check verified Ctrl-Z on a two-stage pipeline, `bg`, `activities`, `fg`, Ctrl-C, command execution after terminal handoff and Ctrl-D. Prompt identity and path rendering still depend on a login session and can be checked manually.

## Known limitations and error handling

- No quoting/escaping, wildcard expansion, environment-variable expansion, command substitution, logical `&&`/`||`, shell scripting constructs or completion. Quote characters are ordinary argument characters; paths containing whitespace cannot be expressed normally. `~` is special only in the documented built-ins.
- Built-in pipelines and asynchronous built-ins remain unsupported. Job-control signals and terminal ownership operate on the original process group. Programs that deliberately change groups or create descendants can fall outside normal group control.
- At most 127 arguments are retained per command. Pipelines with more than 128 stages are rejected before execution. The job table holds 128 entries and an untrackable job is terminated and reaped.
- Generic messages include `Invalid Syntax!`, `Command not found!`, `No such file or directory` and `Unable to create file for writing`. `execvp()` failures all receive the same command-not-found message. Some errors go to stdout rather than stderr. The parent does not propagate child command failures as its exit status.
- Background reaping is driven by shell activity. The shell does not save and restore terminal modes, and job control covers direct children rather than arbitrary descendants.
- Prompt and terminal behavior depend on the session. Signal/terminal job-control behavior remains partly manual verification; this is not a production shell.

## Contributors, academic context and attribution

Developed during Monsoon 2025 at IIIT Hyderabad, **[jainam0210](https://github.com/jainam0210)**. 

The original source files, headers and Makefile were marked as containing **LLM-generated code**. No separately identified course-provided code, third-party source attribution or license file was found. This does not establish independent authorship or grant a license.

Repository hygiene review found no credential literals in the supplied project source/build files. Avoid publishing personal history files. Build outputs `obj/` and `shell.out` are generated artifacts; `.specstory/` contains local tool metadata. They are unnecessary for source review and have been left untouched. The pre-existing untracked `.gitignore` was also left untouched. No student roll numbers are included here.
