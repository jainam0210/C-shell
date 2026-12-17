#ifndef JOBS_H
#define JOBS_H

#include <signal.h>
#include <sys/types.h>
#include "executor.h"

typedef enum { CHILD_RUNNING, CHILD_STOPPED, CHILD_DONE } ChildState;

typedef struct {
    pid_t pid;
    ChildState state;
} JobChild;

typedef struct {
    pid_t pgid;
    char *full_cmd;
    JobChild children[MAX_STAGES];
    int count;
    int live;
    int running;
    int signaled;
    int jid;
} Job;

extern volatile sig_atomic_t fg_pgid;

int init_job_terminal(void);
int give_terminal_to(pid_t pgid);
int add_job(const Job *job, const char *command, int background);
void wait_foreground_job(Job *job);
void terminate_job(Job *job);
void reap_background_jobs(void);
void print_activities(void);
void kill_all_jobs(void);
Job *find_job_by_jid(int jid);
void bring_job_to_foreground(Job *job);
void put_job_in_background(Job *job);

#endif
