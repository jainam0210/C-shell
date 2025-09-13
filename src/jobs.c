// LLM Generated Code Starts
#include "jobs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>

#define MAX_JOBS 128

extern pid_t fg_pgid;
extern char *fg_cmd;

static Job job_list[MAX_JOBS];
static int job_count = 0;
static int next_jid = 1;

int add_job(pid_t pgid, const char *full_cmd, JobState state) {
    if (job_count < MAX_JOBS) {
        job_list[job_count].pgid = pgid;
        job_list[job_count].full_cmd = strdup(full_cmd);
        job_list[job_count].state = state;
        job_list[job_count].jid = next_jid++;
        job_count++;
        return job_list[job_count - 1].jid;
    }
    return -1;
}

static void remove_job_by_index(int index) {
    free(job_list[index].full_cmd);
    for (int i = index; i < job_count - 1; i++) {
        job_list[i] = job_list[i + 1];
    }
    job_count--;
}

void reap_background_jobs() {
    int status;
    pid_t pid;
    for (int i = 0; i < job_count; i++) {
        pid = waitpid(-job_list[i].pgid, &status, WNOHANG | WUNTRACED);
        if (pid > 0) {
            if (WIFEXITED(status)) {
                printf("\n%s with pid %d exited normally\n", job_list[i].full_cmd, job_list[i].pgid);
                remove_job_by_index(i--);
            } else if (WIFSIGNALED(status)) {
                 printf("\n%s with pid %d exited abnormally\n", job_list[i].full_cmd, job_list[i].pgid);
                 remove_job_by_index(i--);
            } else if (WIFSTOPPED(status)) {
                if (job_list[i].state != BG_STOPPED) {
                    job_list[i].state = BG_STOPPED;
                }
            }
        }
    }
}

static int compare_jobs(const void *a, const void *b) {
    Job *job_a = *(Job **)a;
    Job *job_b = *(Job **)b;
    return strcmp(job_a->full_cmd, job_b->full_cmd);
}

void print_activities() {
    reap_background_jobs(); // Update states before printing
    Job *sorted_list[job_count];
    for (int i = 0; i < job_count; i++) {
        sorted_list[i] = &job_list[i];
    }
    qsort(sorted_list, job_count, sizeof(Job *), compare_jobs);
    for (int i = 0; i < job_count; i++) {
        Job *job = sorted_list[i];
        const char *state_str = (job->state == BG_RUNNING) ? "Running" : "Stopped";
        printf("[%d] : %s - %s\n", job->pgid, job->full_cmd, state_str);
    }
}

void kill_all_jobs() {
    for (int i = 0; i < job_count; i++) {
        kill(-job_list[i].pgid, SIGKILL);
    }
}

Job *find_job_by_jid(int jid) {
    if (jid == -1) {
        if (job_count > 0) return &job_list[job_count - 1];
        return NULL;
    }
    for (int i = 0; i < job_count; i++) {
        if (job_list[i].jid == jid) {
            return &job_list[i];
        }
    }
    return NULL;
}

void bring_job_to_foreground(Job *job) {
    printf("%s\n", job->full_cmd);
    
    tcsetpgrp(STDIN_FILENO, job->pgid);

    if (job->state == BG_STOPPED) {
        if (kill(-job->pgid, SIGCONT) < 0) {
            perror("fg: kill (SIGCONT) failed");
        }
    }

    fg_pgid = job->pgid;
    free(fg_cmd);
    fg_cmd = strdup(job->full_cmd);

    int status;
    waitpid(-job->pgid, &status, WUNTRACED);

    tcsetpgrp(STDIN_FILENO, getpgrp());

    if (WIFEXITED(status) || WIFSIGNALED(status)) {
        for(int i = 0; i < job_count; i++) {
            if (job_list[i].jid == job->jid) {
                remove_job_by_index(i);
                break;
            }
        }
    } else if (WIFSTOPPED(status)) {
        job->state = BG_STOPPED;
    }
    
    fg_pgid = 0;
    free(fg_cmd);
    fg_cmd = NULL;
}

void put_job_in_background(Job *job) {
    if (job->state == BG_RUNNING) {
        printf("Job already running\n");
        return;
    }
    if (kill(-job->pgid, SIGCONT) < 0) {
        perror("bg: kill (SIGCONT) failed");
        return;
    }
    job->state = BG_RUNNING;
    printf("[%d] %s &\n", job->jid, job->full_cmd);
}
// LLM Generated Code Ends