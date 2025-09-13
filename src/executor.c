// LLM Generated Code Starts
#include "executor.h"
#include "jobs.h"
#include "intrinsics.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>

pid_t fg_pgid = 0;
extern char *fg_cmd;

static void run_command(Command *cmd) {
    // --- Input Redirection ---
    for (int i = 0; i < cmd->num_input_files; i++) {
        int in_fd = open(cmd->input_files[i], O_RDONLY);
        if (in_fd < 0) {
            printf("No such file or directory\n");
            exit(EXIT_FAILURE);
        }
        close(in_fd);
    }
    if (cmd->num_input_files > 0) {
        char *last_input_file = cmd->input_files[cmd->num_input_files - 1];
        int in_fd = open(last_input_file, O_RDONLY);
        if (in_fd < 0) {
            printf("No such file or directory\n");
            exit(EXIT_FAILURE);
        }
        dup2(in_fd, STDIN_FILENO);
        close(in_fd);
    }
    
    // --- Output Redirection ---
    for (int i = 0; i < cmd->num_output_files - 1; i++) {
        int out_fd = open(cmd->output_files[i], O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (out_fd < 0) {
            printf("Unable to create file for writing\n");
            exit(EXIT_FAILURE);
        }
        close(out_fd);
    }

    if (cmd->num_output_files > 0) {
        char *last_output_file = cmd->output_files[cmd->num_output_files - 1];
        int out_fd;
        int flags = O_WRONLY | O_CREAT;
        flags |= (cmd->append_mode) ? O_APPEND : O_TRUNC;
        out_fd = open(last_output_file, flags, 0644);
        if (out_fd < 0) {
            printf("Unable to create file for writing\n");
            exit(EXIT_FAILURE);
        }
        dup2(out_fd, STDOUT_FILENO);
        close(out_fd);
    }


    if (execvp(cmd->args[0], cmd->args) == -1) {
        printf("Command not found!\n");
        exit(EXIT_FAILURE);
    }
}

void execute_pipeline(Command *commands, int num_commands, int background, char *full_cmd_str) {
    if (num_commands <= 0) return;

    int num_pipes = num_commands - 1;
    int pipe_fds[num_pipes][2];
    pid_t pids[num_commands];
    pid_t pgid = 0;

    for (int i = 0; i < num_pipes; i++) {
        if (pipe(pipe_fds[i]) < 0) {
            perror("pipe failed");
            return;
        }
    }

    for (int i = 0; i < num_commands; i++) {
        pids[i] = fork();
        if (pids[i] < 0) {
            perror("fork failed");
            return;
        }
        if (pids[i] == 0) { // Child
            pgid = (i == 0) ? getpid() : pgid;
            setpgid(0, pgid);
            if (!background) {
                tcsetpgrp(STDIN_FILENO, pgid);
            }
            signal(SIGINT, SIG_DFL);
            signal(SIGTSTP, SIG_DFL);

            if (i > 0) dup2(pipe_fds[i - 1][0], STDIN_FILENO);
            if (i < num_commands - 1) dup2(pipe_fds[i][1], STDOUT_FILENO);
            for (int j = 0; j < num_pipes; j++) {
                close(pipe_fds[j][0]);
                close(pipe_fds[j][1]);
            }
            run_command(&commands[i]);
        }
        if (i == 0) pgid = pids[0];
        setpgid(pids[i], pgid);
    }

    for (int i = 0; i < num_pipes; i++) {
        close(pipe_fds[i][0]);
        close(pipe_fds[i][1]);
    }

    if (background) {
        char cmd_with_ampersand[4096];
        snprintf(cmd_with_ampersand, sizeof(cmd_with_ampersand), "%s&", full_cmd_str);
        int job_num = add_job(pgid, cmd_with_ampersand, BG_RUNNING);
        if (job_num != -1) printf("[%d] %d\n", job_num, pgid);
    } else {
        fg_pgid = pgid;
        int status;
        for (int i = 0; i < num_commands; i++) {
            waitpid(pids[i], &status, WUNTRACED);
        }

        if (WIFSTOPPED(status)) {
            int jid = add_job(pgid, fg_cmd, BG_STOPPED);
            printf("\n[%d] Stopped %s\n", jid, fg_cmd);
        }

        tcsetpgrp(STDIN_FILENO, getpgrp());
        fg_pgid = 0;
    }
}
// LLM Generated Code Ends