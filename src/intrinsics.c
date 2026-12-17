#include "intrinsics.h"
#include "prompt.h"
#include "shell.h"
#include "jobs.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <limits.h>

// --- Static variables for state management ---
static char *previous_cwd = NULL;
enum { MAX_HISTORY = 15 };
static char *history[MAX_HISTORY];
static int history_count = 0;
static char history_path[1024];

// --- Helper Functions ---
static int compare_strings(const void *a, const void *b) {
    return strcmp(*(const char **)a, *(const char **)b);
}

static int parse_number(const char *str, int *number) {
    if (!str || !*str || str[strspn(str, "0123456789")] != '\0') return 0;
    errno = 0;
    long value = strtol(str, NULL, 10);
    if (errno == ERANGE || value > INT_MAX) return 0;
    *number = (int)value;
    return 1;
}

static void store_history(const char *line) {
    char *entry = strdup(line);
    if (!entry) {
        perror("history entry");
        return;
    }
    if (history_count == MAX_HISTORY) {
        free(history[0]);
        memmove(history, history + 1, (MAX_HISTORY - 1) * sizeof(history[0]));
        history_count--;
    }
    history[history_count++] = entry;
}

// --- History Management Implementation ---
void load_history() {
    char *home_dir = getenv("HOME");
    if (home_dir == NULL) return;
    int length = snprintf(history_path, sizeof(history_path), "%s/.my_shell_history", home_dir);
    if (length < 0 || (size_t)length >= sizeof(history_path)) {
        fprintf(stderr, "History path is too long\n");
        history_path[0] = '\0';
        return;
    }
    FILE *file = fopen(history_path, "r");
    if (file == NULL) return;
    char *line = NULL;
    size_t len = 0;
    while (getline(&line, &len, file) != -1) {
        line[strcspn(line, "\n")] = 0;
        if (*line) store_history(line);
    }
    free(line);
    fclose(file);
}
void add_to_history(const char *command_line) {
    char clean_cmd[4096];
    strncpy(clean_cmd, command_line, sizeof(clean_cmd) - 1);
    clean_cmd[sizeof(clean_cmd) - 1] = '\0';
    clean_cmd[strcspn(clean_cmd, "\n")] = 0;
    if (strlen(clean_cmd) == 0 || strncmp(clean_cmd, "log", 3) == 0 || strncmp(clean_cmd, "activities", 10) == 0) {
        return;
    }
    if (history_count > 0 && strcmp(history[history_count - 1], clean_cmd) == 0) {
        return;
    }
    store_history(clean_cmd);
}
void save_history() {
    if (!*history_path) return;
    FILE *file = fopen(history_path, "w");
    if (file == NULL) return;
    for (int i = 0; i < history_count; i++) {
        fprintf(file, "%s\n", history[i]);
    }
    fclose(file);
}
void clear_history_memory() {
    for (int i = 0; i < history_count; i++) {
        free(history[i]);
    }
    history_count = 0;
}

void handle_fg(char **args) {
    Job *job = NULL;
    if (args[1] == NULL) {
        job = find_job_by_jid(-1); // Find most recent job
    } else {
        int jid;
        if (!parse_number(args[1], &jid)) {
            printf("fg: invalid job id\n");
            return;
        }
        job = find_job_by_jid(jid);
    }
    if (job == NULL) {
        printf("No such job\n");
    } else {
        bring_job_to_foreground(job);
    }
}
void handle_bg(char **args) {
    Job *job = NULL;
    if (args[1] == NULL) {
         job = find_job_by_jid(-1); // Find most recent job
    } else {
        int jid;
        if (!parse_number(args[1], &jid)) {
            printf("bg: invalid job id\n");
            return;
        }
        job = find_job_by_jid(jid);
    }
    if (job == NULL) {
        printf("No such job\n");
    } else {
        put_job_in_background(job);
    }
}
void handle_ping(char **args) {
    int number, signal_number;
    if (!parse_number(args[1], &number) || number == 0 ||
        !parse_number(args[2], &signal_number)) {
        printf("Invalid syntax!\n");
        return;
    }
    pid_t pid = number;
    int actual_signal = signal_number % 32;
    if (kill(pid, 0) == -1 && errno == ESRCH) {
        printf("No such process found\n");
        return;
    }
    if (kill(pid, actual_signal) == 0) {
        printf("Sent signal %d to process with pid %d\n", signal_number, pid);
    } else {
        perror("ping: kill failed");
    }
}
void handle_activities(char **args) {
    print_activities();
}

void handle_log(int argc, char **args) {
    if (argc == 1) { // Only "log" was passed
        for (int i = 0; i < history_count; i++) {
            printf("%s\n", history[i]);
        }
    } else if (argc > 1 && strcmp(args[1], "purge") == 0) {
        clear_history_memory();
        if (*history_path) remove(history_path);
    } else if (argc > 2 && strcmp(args[1], "execute") == 0) {
        static int replay_depth;
        int index;
        if (!parse_number(args[2], &index) || index <= 0 || index > history_count) {
            printf("log execute: Invalid index\n");
            return;
        }
        if (replay_depth == MAX_HISTORY) {
            printf("log execute: Replay nesting limit reached\n");
            return;
        }
        char *cmd_copy = strdup(history[history_count - index]);
        if (!cmd_copy) {
            perror("history replay");
            return;
        }
        printf("Executing: %s\n", cmd_copy);
        replay_depth++;
        process_line(cmd_copy, 1);
        replay_depth--;
        free(cmd_copy);
    } else if (argc > 1 && strcmp(args[1], "execute") == 0) {
        printf("log execute: Missing index\n");
    } else {
        printf("log: invalid arguments\n");
    }
}

void handle_hop(char **args) {
    if (args[1] == NULL) {
        char *current_cwd = getcwd(NULL, 0);
        if (current_cwd && chdir(shell_home_dir) == 0) {
            free(previous_cwd);
            previous_cwd = current_cwd;
        } else {
            printf("No such directory!\n");
            free(current_cwd);
        }
        return;
    }
    int i = 1;
    while (args[i] != NULL) {
        char *current_cwd = getcwd(NULL, 0);
        char *target = args[i];
        int status = -1;
        if (strcmp(target, "~") == 0) status = chdir(shell_home_dir);
        else if (strcmp(target, ".") == 0) {
            free(current_cwd); i++; continue;
        } else if (strcmp(target, "..") == 0) status = chdir("..");
        else if (strcmp(target, "-") == 0) {
            if (previous_cwd) status = chdir(previous_cwd);
            else { free(current_cwd); i++; continue; }
        } else status = chdir(target);
        if (status == 0) {
            free(previous_cwd);
            previous_cwd = current_cwd;
        } else {
            printf("No such directory!\n");
            free(current_cwd);
        }
        i++;
    }
}
void handle_reveal(char **args) {
    int show_hidden = 0, long_format = 0, dir_arg_count = 0;
    char *target_arg = NULL;
    for (int i = 1; args[i] != NULL; i++) {
        if (args[i][0] == '-' && strcmp(args[i],"-") != 0) {
            for (int j = 1; args[i][j] != '\0'; j++) {
                if (args[i][j] == 'a') show_hidden = 1;
                else if (args[i][j] == 'l') long_format = 1;
            }
        } else {
            dir_arg_count++;
            target_arg = args[i];
        }
    }
    if (dir_arg_count > 1) {
        printf("reveal: Invalid Syntax!\n");
        return;
    }
    const char *target_path = target_arg ? target_arg : ".";
    if (strcmp(target_path, "~") == 0) target_path = shell_home_dir;
    else if (strcmp(target_path, "-") == 0) {
        if (previous_cwd == NULL) { printf("No such directory!\n"); return; }
        target_path = previous_cwd;
    }
    DIR *dir = opendir(target_path);
    if (dir == NULL) { printf("No such directory!\n"); return; }
    struct dirent *entry;
    char **entries = NULL;
    size_t count = 0;
    while ((entry = readdir(dir)) != NULL) {
        if (!show_hidden && entry->d_name[0] == '.') continue;
        char **next = realloc(entries, (count + 1) * sizeof(*next));
        if (!next) {
            perror("directory entries");
            break;
        }
        entries = next;
        entries[count] = strdup(entry->d_name);
        if (!entries[count]) {
            perror("directory entry");
            break;
        }
        count++;
    }
    closedir(dir);
    if (count > 0) {
        qsort(entries, count, sizeof(char *), compare_strings);
        for (size_t i = 0; i < count; i++) {
            printf("%s%s", entries[i], long_format ? "\n" : "  ");
        }
        if (!long_format) printf("\n");
    }
    for (size_t i = 0; i < count; i++) free(entries[i]);
    free(entries);
}
