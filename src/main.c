#include "prompt.h"
#include "parser.h"
#include "intrinsics.h"
#include "shell.h"
#include "executor.h"
#include "jobs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <fcntl.h>

static void forward_signal(int signo) {
    int saved_errno = errno;
    if (fg_pgid > 0) kill(-fg_pgid, signo);
    errno = saved_errno;
}

static int restore_fd(int backup, int target) {
    if (backup < 0) return 0;
    int result;
    do { result = dup2(backup, target); } while (result < 0 && errno == EINTR);
    close(backup);
    return result;
}

static int run_builtin(Command *cmd, int argc) {
    const char *name = cmd->args[0];
    if (strcmp(name, "hop") && strcmp(name, "fg") && strcmp(name, "bg") &&
        strcmp(name, "ping") && strcmp(name, "log") && strcmp(name, "reveal") &&
        strcmp(name, "activities")) return 0;

    int input = -1, output = -1;
    if (cmd->num_output_files && fflush(stdout) == EOF) {
        perror("flush before redirection");
        clearerr(stdout);
        return 1;
    }
    if (cmd->num_input_files &&
        (input = fcntl(STDIN_FILENO, F_DUPFD_CLOEXEC, 3)) < 0) goto backup_error;
    if (cmd->num_output_files &&
        (output = fcntl(STDOUT_FILENO, F_DUPFD_CLOEXEC, 3)) < 0) goto backup_error;

    if (apply_redirections(cmd, 0) == 0) {
        if (!strcmp(name, "hop")) handle_hop(cmd->args);
        else if (!strcmp(name, "fg")) handle_fg(cmd->args);
        else if (!strcmp(name, "bg")) handle_bg(cmd->args);
        else if (!strcmp(name, "ping")) handle_ping(cmd->args);
        else if (!strcmp(name, "log")) handle_log(argc, cmd->args);
        else if (!strcmp(name, "reveal")) handle_reveal(cmd->args);
        else handle_activities(cmd->args);
    }
    if (output >= 0 && fflush(stdout) == EOF) {
        perror("flush redirected output");
        clearerr(stdout);
    }
    int input_result = restore_fd(input, STDIN_FILENO);
    int output_result = restore_fd(output, STDOUT_FILENO);
    if (input_result < 0 || output_result < 0) {
        fprintf(stderr, "Unable to restore shell standard streams\n");
        kill_all_jobs();
        exit(EXIT_FAILURE);
    }
    return 1;

backup_error:
    perror("save standard descriptor");
    if (input >= 0) close(input);
    return 1;
}

static int append_path(char ***paths, size_t *count, char *path) {
    char **next = realloc(*paths, (*count + 1) * sizeof(*next));
    if (!next) return -1;
    *paths = next;
    next[(*count)++] = path;
    return 0;
}

static void process_command_group(const char *group, int background) {
    Command commands[MAX_STAGES] = {0};
    int stages = 1, argc = 0, first_argc = 0;
    char *storage = malloc(strlen(group) + 1);
    if (!storage) {
        perror("command storage");
        return;
    }
    char *out = storage;
    const char *cursor = group;
    const char *start;
    TokenType token;
    while ((token = next_token(&cursor, &start)) != TOKEN_END) {
        if (token == TOKEN_PIPE) {
            if (stages == MAX_STAGES) {
                printf("Too many pipeline stages!\n");
                goto cleanup;
            }
            if (stages == 1) first_argc = argc;
            stages++;
            argc = 0;
            continue;
        }
        Command *cmd = &commands[stages - 1];
        TokenType op = token;
        if (op != TOKEN_NAME) token = next_token(&cursor, &start);
        if (token != TOKEN_NAME) goto cleanup; // The full line was already validated.
        if (op == TOKEN_NAME && argc == MAX_ARGS - 1) continue;
        size_t len = (size_t)(cursor - start);
        memcpy(out, start, len);
        out[len] = '\0';
        if (op == TOKEN_NAME) {
            cmd->args[argc++] = out;
        } else if (op == TOKEN_IN) {
            if (append_path(&cmd->input_files, &cmd->num_input_files, out) < 0) goto alloc_error;
        } else {
            if (append_path(&cmd->output_files, &cmd->num_output_files, out) < 0) goto alloc_error;
            cmd->append_mode = op == TOKEN_APPEND;
        }
        out += len + 1;
    }
    if (commands[0].args[0] && !run_builtin(&commands[0], stages == 1 ? argc : first_argc))
        execute_pipeline(commands, stages, background, group);
    goto cleanup;

alloc_error:
    perror("redirection storage");
cleanup:
    for (int i = 0; i < stages; i++) {
        free(commands[i].input_files);
        free(commands[i].output_files);
    }
    free(storage);
}

void process_line(char *line, int is_from_history) {
    if (!is_from_history) add_to_history(line);
    if (!is_valid_command(line)) {
        printf("Invalid Syntax!\n");
        return;
    }
    // The input line belongs to the loop (or to history replay) and is mutable.
    char *cursor = line;
    while (*cursor) {
        char *end = strpbrk(cursor, ";&");
        int background = end && *end == '&';
        if (end) *end = '\0';
        process_command_group(cursor, background);
        if (!end) break;
        cursor = end + 1;
    }
}

static void shell_loop(void) {
    char *line = NULL;
    size_t len = 0;
    while (1) {
        reap_background_jobs();
        display_prompt();
        if (getline(&line, &len, stdin) == -1) {
            printf("logout\n");
            kill_all_jobs();
            break;
        }
        process_line(line, 0);
    }
    free(line);
}

int main(void) {
    struct sigaction action = { .sa_handler = forward_signal, .sa_flags = SA_RESTART };
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) < 0 || sigaction(SIGTSTP, &action, NULL) < 0 ||
        signal(SIGTTIN, SIG_IGN) == SIG_ERR || signal(SIGTTOU, SIG_IGN) == SIG_ERR) {
        perror("shell signal setup");
        return EXIT_FAILURE;
    }
    if (fcntl(STDIN_FILENO, F_GETFD) < 0 || fcntl(STDOUT_FILENO, F_GETFD) < 0) {
        perror("shell standard streams");
        return EXIT_FAILURE;
    }
    if (init_job_terminal() < 0) return EXIT_FAILURE;
    shell_home_dir = getcwd(NULL, 0);
    if (!shell_home_dir) {
        perror("getcwd");
        return EXIT_FAILURE;
    }
    load_history();
    shell_loop();
    save_history();
    clear_history_memory();
    free(shell_home_dir);
    return 0;
}
