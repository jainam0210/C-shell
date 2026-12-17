#include "jobs.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_JOBS 128

volatile sig_atomic_t fg_pgid;
static int terminal_fd = -1;
static Job job_list[MAX_JOBS];
static int job_count;
static int next_jid = 1;

int init_job_terminal(void) {
    if (!isatty(STDIN_FILENO)) return 0;
    if (getpgrp() != getpid() && setpgid(0, 0) < 0) {
        perror("shell setpgid");
        return -1;
    }
    // Keep terminal access even when a built-in redirects stdin.
    terminal_fd = fcntl(STDIN_FILENO, F_DUPFD_CLOEXEC, 3);
    if (terminal_fd < 0) {
        perror("save terminal descriptor");
        return -1;
    }
    return give_terminal_to(getpgrp());
}

int give_terminal_to(pid_t pgid) {
    if (terminal_fd < 0) return 0;
    int result;
    do { result = tcsetpgrp(terminal_fd, pgid); } while (result < 0 && errno == EINTR);
    if (result < 0) perror("tcsetpgrp");
    return result;
}

int add_job(const Job *job, const char *command, int background) {
    if (job_count == MAX_JOBS || next_jid == INT_MAX) {
        fprintf(stderr, "Unable to track more jobs\n");
        return -1;
    }
    size_t len = strlen(command);
    char *text = malloc(len + 1 + background);
    if (!text) {
        perror("job command");
        return -1;
    }
    memcpy(text, command, len);
    if (background) text[len++] = '&';
    text[len] = '\0';
    job_list[job_count] = *job;
    job_list[job_count].full_cmd = text;
    job_list[job_count++].jid = next_jid;
    return next_jid++;
}

static void remove_job(int index) {
    free(job_list[index].full_cmd);
    job_count--;
    memmove(&job_list[index], &job_list[index + 1],
            (job_count - index) * sizeof(job_list[0]));
}

static void update_child(Job *job, pid_t pid, ChildState state) {
    for (int i = 0; i < job->count; i++) {
        JobChild *child = &job->children[i];
        if (child->pid != pid || child->state == CHILD_DONE) continue;
        if (child->state == CHILD_RUNNING) job->running--;
        if (state == CHILD_RUNNING) job->running++;
        if (state == CHILD_DONE) job->live--;
        child->state = state;
        return;
    }
}

/* All status collection stays synchronous, so no handler can steal a wait. */
static int collect_status(Job *job, pid_t target, int flags) {
    int status;
    pid_t pid;
    do { pid = waitpid(target, &status, flags); } while (pid < 0 && errno == EINTR);
    if (pid <= 0) {
        if (pid < 0 && errno != ECHILD) perror("waitpid");
        return (int)pid;
    }
    if (WIFEXITED(status) || WIFSIGNALED(status)) {
        if (WIFSIGNALED(status)) job->signaled = 1;
        update_child(job, pid, CHILD_DONE);
    } else if (WIFSTOPPED(status)) {
        update_child(job, pid, CHILD_STOPPED);
    } else if (WIFCONTINUED(status)) {
        update_child(job, pid, CHILD_RUNNING);
    }
    return 1;
}

void wait_foreground_job(Job *job) {
    while (job->running > 0) {
        if (collect_status(job, -job->pgid, WUNTRACED | WCONTINUED) < 0) {
            // A program can leave its original group. It is still our child.
            for (int i = 0; i < job->count; i++) {
                JobChild *child = &job->children[i];
                while (child->state == CHILD_RUNNING) {
                    if (collect_status(job, child->pid, WUNTRACED) < 0) {
                        update_child(job, child->pid, CHILD_DONE);
                    }
                }
            }
        }
    }
    give_terminal_to(getpgrp());
    fg_pgid = 0;
}

void reap_background_jobs(void) {
    for (int i = 0; i < job_count; i++) {
        Job *job = &job_list[i];
        for (int j = 0; j < job->count; j++) {
            JobChild *child = &job->children[j];
            while (child->state != CHILD_DONE &&
                   collect_status(job, child->pid, WNOHANG | WUNTRACED | WCONTINUED) > 0)
                continue;
        }
        if (job->live == 0) {
            printf("\n%s with pid %d exited %snormally\n",
                   job->full_cmd, job->pgid, job->signaled ? "ab" : "");
            remove_job(i--);
        }
    }
}

static int compare_jobs(const void *a, const void *b) {
    const Job *const *job_a = a;
    const Job *const *job_b = b;
    return strcmp((*job_a)->full_cmd, (*job_b)->full_cmd);
}

void print_activities(void) {
    reap_background_jobs();
    Job *sorted_list[MAX_JOBS];
    for (int i = 0; i < job_count; i++) sorted_list[i] = &job_list[i];
    qsort(sorted_list, job_count, sizeof(sorted_list[0]), compare_jobs);
    for (int i = 0; i < job_count; i++) {
        Job *job = sorted_list[i];
        printf("[%d] : %s - %s\n", job->pgid, job->full_cmd, job->running ? "Running" : "Stopped");
    }
}

void terminate_job(Job *job) {
    if (job->pgid > 0 && kill(-job->pgid, SIGKILL) < 0 && errno != ESRCH)
        perror("kill job group");
    for (int i = 0; i < job->count; i++) {
        JobChild *child = &job->children[i];
        if (child->state != CHILD_DONE && kill(child->pid, SIGKILL) < 0 && errno != ESRCH)
            perror("kill job child");
    }
    for (int i = 0; i < job->count; i++) {
        JobChild *child = &job->children[i];
        while (child->state != CHILD_DONE && collect_status(job, child->pid, 0) > 0)
            continue;
    }
}

void kill_all_jobs(void) {
    while (job_count > 0) {
        terminate_job(&job_list[job_count - 1]);
        remove_job(job_count - 1);
    }
}

Job *find_job_by_jid(int jid) {
    reap_background_jobs();
    if (jid == -1) return job_count ? &job_list[job_count - 1] : NULL;
    for (int i = 0; i < job_count; i++)
        if (job_list[i].jid == jid) return &job_list[i];
    return NULL;
}

static int continue_job(Job *job) {
    if (kill(-job->pgid, SIGCONT) < 0) {
        perror("job SIGCONT");
        return -1;
    }
    for (int i = 0; i < job->count; i++) {
        JobChild *child = &job->children[i];
        if (child->state == CHILD_STOPPED &&
            (getpgid(child->pid) == job->pgid || kill(child->pid, SIGCONT) == 0))
            update_child(job, child->pid, CHILD_RUNNING);
    }
    return 0;
}

void bring_job_to_foreground(Job *job) {
    printf("%s\n", job->full_cmd);
    fflush(stdout);
    fg_pgid = job->pgid;
    if (give_terminal_to(job->pgid) < 0 ||
        (job->running < job->live && continue_job(job) < 0)) {
        give_terminal_to(getpgrp());
        fg_pgid = 0;
        return;
    }
    wait_foreground_job(job);
    if (!job->live) remove_job((int)(job - job_list));
}

void put_job_in_background(Job *job) {
    if (job->running == job->live) {
        printf("Job already running\n");
        return;
    }
    if (continue_job(job) == 0) printf("[%d] %s &\n", job->jid, job->full_cmd);
}
