// LLM Generated Code Starts
#include "prompt.h"
#include <stdio.h>
#include <stdlib.h> // For malloc, free
#include <string.h>
#include <unistd.h> // For sysconf, getcwd, gethostname, getlogin_r

// Definition for the global home directory pointer. Its memory is managed in main.c.
char *shell_home_dir;

void display_prompt() {
    // 1. Determine required buffer sizes at runtime
    long login_name_max = sysconf(_SC_LOGIN_NAME_MAX);
    if (login_name_max == -1) {
        login_name_max = 256; // Provide a safe fallback
    }

    long host_name_max = sysconf(_SC_HOST_NAME_MAX);
    if (host_name_max == -1) {
        host_name_max = 256; // Provide a safe fallback
    }

    // 2. Allocate memory from the heap
    char *username = malloc(login_name_max);
    char *hostname = malloc(host_name_max);
    // getcwd will allocate memory for cwd if the first argument is NULL
    char *cwd = getcwd(NULL, 0);
    char *display_path = NULL;

    // Gracefully handle allocation failures
    if (!username || !hostname || !cwd) {
        perror("Error: Failed to allocate memory for prompt");
        free(username);
        free(hostname);
        free(cwd);
        return;
    }

    // 3. Get Username and Hostname
    if (getlogin_r(username, login_name_max) != 0 || gethostname(hostname, host_name_max) != 0) {
        perror("Error: Could not retrieve user or host info");
        goto cleanup; // Use goto for centralized cleanup
    }

    // 4. Format the Path
    size_t home_len = strlen(shell_home_dir);
    // Allocate enough space for the display path
    display_path = malloc(strlen(cwd) + 2); // +2 for '~' and null terminator
    if (!display_path) {
        perror("Error: Failed to allocate memory for display path");
        goto cleanup;
    }

    if (strncmp(shell_home_dir, cwd, home_len) == 0 && (strlen(cwd) == home_len || cwd[home_len] == '/')) {
        // Path is inside home, so abbreviate with '~'
        snprintf(display_path, strlen(cwd) + 2, "~%s", cwd + home_len);
    } else {
        // Path is outside home, use the absolute path
        strcpy(display_path, cwd);
    }

    // 5. Print the formatted prompt
    printf("<%s@%s:%s> ", username, hostname, display_path);
    fflush(stdout);

// 6. Centralized Cleanup
cleanup:
    free(username);
    free(hostname);
    free(cwd);
    free(display_path);
}
// LLM Generated Code Ends