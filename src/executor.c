#include "executor.h"
#include "jobs.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int redirect_fd(int fd, int target) {
    if (fd == target) return 0;
    int result = dup2(fd, target);
    int saved_errno = errno;
    close(fd);
    if (result < 0) {
        errno = saved_errno;
        perror("dup2");
    }
    return result;
}

int apply_redirections(const Command *cmd, int check_all_inputs) {
    size_t start = check_all_inputs || !cmd->num_input_files ? 0 : cmd->num_input_files - 1;
    for (size_t i = start; i < cmd->num_input_files; i++) {
        int fd = open(cmd->input_files[i], O_RDONLY);
        if (fd < 0) {
            dprintf(STDOUT_FILENO, "No such file or directory\n");
            return -1;
        }
        if (i + 1 == cmd->num_input_files) {
            if (redirect_fd(fd, STDIN_FILENO) < 0) return -1;
        } else close(fd);
    }
    for (size_t i = 0; i < cmd->num_output_files; i++) {
        int last = i + 1 == cmd->num_output_files;
        int flags = O_WRONLY | O_CREAT | (last && cmd->append_mode ? O_APPEND : O_TRUNC);
        int fd = open(cmd->output_files[i], flags, 0644);
        if (fd < 0) {
            dprintf(STDOUT_FILENO, "Unable to create file for writing\n");
            return -1;
        }
        if (last) {
            if (redirect_fd(fd, STDOUT_FILENO) < 0) return -1;
        } else close(fd);
    }
    return 0;
}

static void close_pipes(int pipes[][2], int count) {
    for (int i = 0; i < count; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }
}

void execute_pipeline(Command *commands, int num_commands, int background, const char *full_cmd_str) {
    int pipes[MAX_STAGES - 1][2], gate[2];
    int opened = 0;
    Job job = {0};
    if (fflush(stdout) == EOF) {
        perror("flush before fork");
        clearerr(stdout);
        return;
    }
    // Hold children until process groups and the foreground terminal are set.
    if (pipe(gate) < 0) {
        perror("launch pipe");
        return;
    }
    for (; opened < num_commands - 1; opened++) {
        if (pipe(pipes[opened]) < 0) {
            perror("pipe failed");
            goto failure;
        }
    }
    sigset_t blocked, previous;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGTSTP);
    if (sigprocmask(SIG_BLOCK, &blocked, &previous) < 0) {
        perror("block launch signals");
        goto failure;
    }
    for (int i = 0; i < num_commands; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork failed");
            goto blocked_failure;
        }
        if (pid == 0) {
            close(gate[1]);
            if (setpgid(0, job.pgid) < 0 ||
                signal(SIGINT, SIG_DFL) == SIG_ERR || signal(SIGTSTP, SIG_DFL) == SIG_ERR ||
                signal(SIGTTIN, SIG_DFL) == SIG_ERR || signal(SIGTTOU, SIG_DFL) == SIG_ERR ||
                sigprocmask(SIG_SETMASK, &previous, NULL) < 0) {
                perror("child process setup");
                _exit(EXIT_FAILURE);
            }
            char byte;
            ssize_t result;
            do { result = read(gate[0], &byte, 1); } while (result < 0 && errno == EINTR);
            close(gate[0]);
            if (result != 0) {
                perror("launch pipe read");
                _exit(EXIT_FAILURE);
            }
            if ((i > 0 && dup2(pipes[i - 1][0], STDIN_FILENO) < 0) ||
                (i + 1 < num_commands && dup2(pipes[i][1], STDOUT_FILENO) < 0)) {
                perror("pipeline dup2");
                _exit(EXIT_FAILURE);
            }
            close_pipes(pipes, opened);
            if (apply_redirections(&commands[i], 1) < 0) _exit(EXIT_FAILURE);
            execvp(commands[i].args[0], commands[i].args);
            dprintf(STDOUT_FILENO, "Command not found!\n");
            _exit(EXIT_FAILURE);
        }
        if (i == 0) job.pgid = pid;
        job.children[job.count++] = (JobChild){pid, CHILD_RUNNING};
        job.live++;
        job.running++;
        if (setpgid(pid, job.pgid) < 0) {
            perror("parent setpgid");
            goto blocked_failure;
        }
    }

    if (background) {
        int jid = add_job(&job, full_cmd_str, 1);
        if (jid < 0) goto blocked_failure;
        printf("[%d] %d\n", jid, job.pgid);
    } else {
        fg_pgid = job.pgid;
        if (give_terminal_to(job.pgid) < 0) {
            fg_pgid = 0;
            goto blocked_failure;
        }
    }

    sigprocmask(SIG_SETMASK, &previous, NULL);
    close_pipes(pipes, opened);
    close(gate[0]);
    close(gate[1]);
    if (!background) {
        wait_foreground_job(&job);
        if (job.live) {
            int jid = add_job(&job, full_cmd_str, 0);
            if (jid < 0) terminate_job(&job);
            else printf("\n[%d] Stopped %s\n", jid, full_cmd_str);
        }
    }
    return;

blocked_failure:
    sigprocmask(SIG_SETMASK, &previous, NULL);
failure:
    close_pipes(pipes, opened);
    close(gate[0]);
    // Terminate partially launched children before releasing the gate.
    terminate_job(&job);
    close(gate[1]);
}
