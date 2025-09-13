// LLM Generated Code Starts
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
#include <fcntl.h>

extern pid_t fg_pgid;
char *fg_cmd = NULL;

void sigint_handler(int signo) {
    if (fg_pgid > 0) {
        kill(-fg_pgid, SIGINT);
    }
}

void sigtstp_handler(int signo) {
    if (fg_pgid > 0) {
        kill(-fg_pgid, SIGTSTP);
    }
}

void process_command_group(char *group, int background);

void process_line(char *line, int is_from_history) {
    if (!is_from_history) add_to_history(line);
    if (!is_valid_command(line)) {
        printf("Invalid Syntax!\n");
        return;
    }
    char *line_copy = strdup(line);
    char *cursor = line_copy;
    while (*cursor) {
        char *end = strpbrk(cursor, ";&");
        int background = 0;
        if (end) {
            if (*end == '&') background = 1;
            *end = '\0';
        }
        process_command_group(cursor, background);
        if (end) cursor = end + 1;
        else break;
    }
    free(line_copy);
}

void process_command_group(char *group, int background) {
    char *group_copy = strdup(group);
    Command commands[MAX_ARGS];
    int num_commands = 0;
    char *cmd_str;
    char *saveptr1;

    for (cmd_str = strtok_r(group_copy, "|", &saveptr1); cmd_str != NULL;
         cmd_str = strtok_r(NULL, "|", &saveptr1)) {
        Command *cmd = &commands[num_commands];
        cmd->input_files = NULL;
        cmd->output_files = NULL;
        cmd->num_input_files = 0;
        cmd->num_output_files = 0;
        cmd->append_mode = 0;
        int argc = 0;
        char *token;
        char *saveptr2;
        for (token = strtok_r(cmd_str, " \t\n\r", &saveptr2); token != NULL;
             token = strtok_r(NULL, " \t\n\r", &saveptr2)) {
            if (strcmp(token, "<") == 0) {
                token = strtok_r(NULL, " \t\n\r", &saveptr2);
                if (token) {
                    cmd->num_input_files++;
                    cmd->input_files = realloc(cmd->input_files, cmd->num_input_files * sizeof(char *));
                    cmd->input_files[cmd->num_input_files - 1] = token;
                }
            } else if (strcmp(token, ">") == 0) {
                token = strtok_r(NULL, " \t\n\r", &saveptr2);
                if (token) {
                    cmd->num_output_files++;
                    cmd->output_files = realloc(cmd->output_files, cmd->num_output_files * sizeof(char *));
                    cmd->output_files[cmd->num_output_files - 1] = token;
                    cmd->append_mode = 0;
                }
            } else if (strcmp(token, ">>") == 0) {
                token = strtok_r(NULL, " \t\n\r", &saveptr2);
                if (token) {
                    cmd->num_output_files++;
                    cmd->output_files = realloc(cmd->output_files, cmd->num_output_files * sizeof(char *));
                    cmd->output_files[cmd->num_output_files - 1] = token;
                    cmd->append_mode = 1;
                }
            } else {
                if (argc < MAX_ARGS - 1) cmd->args[argc++] = token;
            }
        }
        cmd->args[argc] = NULL;
        if (argc > 0) num_commands++;
    }

    if (num_commands > 0) {
        if (!background) {
            free(fg_cmd);
            fg_cmd = strdup(group);
        }

        int argc = 0;
        for (argc = 0; commands[0].args[argc] != NULL; argc++);

        char *cmd_name = commands[0].args[0];
        if (strcmp(cmd_name, "hop") == 0 || strcmp(cmd_name, "fg") == 0 ||
            strcmp(cmd_name, "bg") == 0 || strcmp(cmd_name, "ping") == 0 ||
            strcmp(cmd_name, "log") == 0 || strcmp(cmd_name, "reveal") == 0 ||
            strcmp(cmd_name, "activities") == 0) {
            
            int stdin_backup = dup(STDIN_FILENO);
            int stdout_backup = dup(STDOUT_FILENO);

            if (commands[0].num_input_files > 0) {
                char *last_input_file = commands[0].input_files[commands[0].num_input_files - 1];
                int in_fd = open(last_input_file, O_RDONLY);
                if (in_fd < 0) {
                    printf("No such file or directory\n");
                    goto cleanup_and_restore;
                }
                dup2(in_fd, STDIN_FILENO);
                close(in_fd);
            }

            if (commands[0].num_output_files > 0) {
                 for (int i = 0; i < commands[0].num_output_files - 1; i++) {
                    int out_fd = open(commands[0].output_files[i], O_WRONLY | O_CREAT | O_TRUNC, 0644);
                    if (out_fd < 0) {
                        printf("Unable to create file for writing\n");
                        goto cleanup_and_restore;
                    }
                    close(out_fd);
                }
                char *last_output_file = commands[0].output_files[commands[0].num_output_files - 1];
                int out_fd;
                int flags = O_WRONLY | O_CREAT;
                flags |= (commands[0].append_mode) ? O_APPEND : O_TRUNC;
                out_fd = open(last_output_file, flags, 0644);
                if (out_fd < 0) {
                    printf("Unable to create file for writing\n");
                    goto cleanup_and_restore;
                }
                dup2(out_fd, STDOUT_FILENO);
                close(out_fd);
            }
            
            if (strcmp(cmd_name, "hop") == 0) handle_hop(commands[0].args);
            else if (strcmp(cmd_name, "fg") == 0) handle_fg(commands[0].args);
            else if (strcmp(cmd_name, "bg") == 0) handle_bg(commands[0].args);
            else if (strcmp(cmd_name, "ping") == 0) handle_ping(commands[0].args);
            else if (strcmp(cmd_name, "log") == 0) handle_log(argc, commands[0].args);
            else if (strcmp(cmd_name, "reveal") == 0) handle_reveal(commands[0].args);
            else if (strcmp(cmd_name, "activities") == 0) handle_activities(commands[0].args);

        cleanup_and_restore:
            dup2(stdin_backup, STDIN_FILENO);
            dup2(stdout_backup, STDOUT_FILENO);
            close(stdin_backup);
            close(stdout_backup);

        } else {
            execute_pipeline(commands, num_commands, background, group);
        }
    }

    for (int i = 0; i < num_commands; i++) {
        free(commands[i].input_files);
        free(commands[i].output_files);
    }
    free(group_copy);
}

void shell_loop() {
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

int main() {
    signal(SIGINT, sigint_handler);
    signal(SIGTSTP, sigtstp_handler);
    signal(SIGTTIN, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);
    
    setpgid(0, 0);
    tcsetpgrp(STDIN_FILENO, getpgrp());

    shell_home_dir = getcwd(NULL, 0);
    load_history();
    shell_loop();
    save_history();
    clear_history_memory();
    free(shell_home_dir);
    return 0;
}
// LLM Generated Code Ends