//LLM Generated Code Starts
#ifndef JOBS_H
#define JOBS_H

#include <sys/types.h>

// Represents the state of a background job.
typedef enum {
    BG_RUNNING,
    BG_STOPPED
} JobState;

// Represents a single job in the job list.
typedef struct {
    pid_t pgid;
    char *full_cmd;
    JobState state;
    int jid; // 1-based job ID
} Job;


/**
 * @brief Adds a new background job to the job list.
 * @param pgid The process group ID of the job.
 * @param full_cmd The original, full command line of the job.
 * @param state The initial state of the job (Running or Stopped).
 * @return The 1-based job number, or -1 on failure.
 */
int add_job(pid_t pgid, const char *full_cmd, JobState state);

/**
 * @brief Checks for any completed background jobs and prints their status.
 */
void reap_background_jobs();

/**
 * @brief Prints the list of all currently active (running or stopped) jobs.
 */
void print_activities();

/**
 * @brief Kills all running or stopped jobs. Used for shell exit.
 */
void kill_all_jobs();

/**
 * @brief Finds a job by its job ID (jid).
 * @param jid The 1-based job ID to find. If -1, finds the most recent job.
 * @return A pointer to the job if found, otherwise NULL.
 */
Job *find_job_by_jid(int jid);

/**
 * @brief Brings a job to the foreground.
 * @param job A pointer to the job to bring to the foreground.
 */
void bring_job_to_foreground(Job *job);

/**
 * @brief Resumes a stopped job in the background.
 * @param job A pointer to the job to resume.
 */
void put_job_in_background(Job *job);


#endif 
//LLM Generated Code Ends