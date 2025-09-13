// LLM Generated Code Starts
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

// --- Static variables for state management ---
static char *previous_cwd = NULL;
static char **history = NULL;
static int history_count = 0;
static const int MAX_HISTORY = 15;
static char history_path[1024];

// --- Helper Functions ---
static int compare_strings(const void *a, const void *b) {
    return strcmp(*(const char **)a, *(const char **)b);
}

static int is_numeric(const char *str) {
    if (str == NULL || *str == '\0') return 0;
    while (*str) {
        if (*str < '0' || *str > '9') return 0;
        str++;
    }
    return 1;
}

// --- History Management Implementation ---
void load_history() {
    char *home_dir = getenv("HOME");
    if (home_dir == NULL) return;
    snprintf(history_path, sizeof(history_path), "%s/.my_shell_history", home_dir);
    FILE *file = fopen(history_path, "r");
    if (file == NULL) return;
    char *line = NULL;
    size_t len = 0;
    while (getline(&line, &len, file) != -1) {
        line[strcspn(line, "\n")] = 0;
        if (strlen(line) > 0) {
            history = realloc(history, (history_count + 1) * sizeof(char *));
            history[history_count++] = strdup(line);
        }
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
    if (history_count == MAX_HISTORY) {
        free(history[0]);
        for (int i = 0; i < MAX_HISTORY - 1; i++) {
            history[i] = history[i + 1];
        }
        history_count--;
    }
    history = realloc(history, (history_count + 1) * sizeof(char *));
    history[history_count++] = strdup(clean_cmd);
}
void save_history() {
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
    free(history);
    history = NULL;
    history_count = 0;
}

void handle_fg(char **args) {
    Job *job = NULL;
    if (args[1] == NULL) {
        job = find_job_by_jid(-1); // Find most recent job
    } else {
        if (!is_numeric(args[1])) {
            printf("fg: invalid job id\n");
            return;
        }
        job = find_job_by_jid(atoi(args[1]));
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
        if (!is_numeric(args[1])) {
            printf("bg: invalid job id\n");
            return;
        }
        job = find_job_by_jid(atoi(args[1]));
    }
    if (job == NULL) {
        printf("No such job\n");
    } else {
        put_job_in_background(job);
    }
}
void handle_ping(char **args) {
    if (args[1] == NULL || args[2] == NULL || !is_numeric(args[1]) || !is_numeric(args[2])) {
        printf("Invalid syntax!\n");
        return;
    }
    pid_t pid = atoi(args[1]);
    int signal_number = atoi(args[2]);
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
        remove(history_path);
    } else if (argc > 2 && strcmp(args[1], "execute") == 0) {
        int index = atoi(args[2]);
        if (index <= 0 || index > history_count) {
            printf("log execute: Invalid index\n");
            return;
        }
        char *cmd_to_run = history[history_count - index];
        printf("Executing: %s\n", cmd_to_run);
        char* cmd_copy = strdup(cmd_to_run);
        process_line(cmd_copy, 1);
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
    char path_buffer[4096];
    char *target_path = path_buffer;
    if (target_arg == NULL) strcpy(target_path, ".");
    else if (strcmp(target_arg, "~") == 0) strcpy(target_path, shell_home_dir);
    else if (strcmp(target_arg, "-") == 0) {
        if (previous_cwd == NULL) { printf("No such directory!\n"); return; }
        strcpy(target_path, previous_cwd);
    } else strcpy(target_path, target_arg);
    DIR *dir = opendir(target_path);
    if (dir == NULL) { printf("No such directory!\n"); return; }
    struct dirent *entry;
    char **entries = NULL;
    int count = 0;
    while ((entry = readdir(dir)) != NULL) {
        if (!show_hidden && entry->d_name[0] == '.') continue;
        entries = realloc(entries, (count + 1) * sizeof(char *));
        entries[count++] = strdup(entry->d_name);
    }
    closedir(dir);
    if (count > 0) {
        qsort(entries, count, sizeof(char *), compare_strings);
        for (int i = 0; i < count; i++) {
            printf("%s%s", entries[i], long_format ? "\n" : "  ");
        }
        if (!long_format) printf("\n");
    }
    for (int i = 0; i < count; i++) free(entries[i]);
    free(entries);
}
// LLM Generated Code Ends