//LLM Generated Code Starts
#ifndef PROMPT_H
#define PROMPT_H

// Use a pointer for the home directory, to be allocated dynamically at runtime.
extern char *shell_home_dir;

/**
 * @brief Displays the shell prompt in the format <Username@SystemName:current_path>.
 *
 * It dynamically allocates memory for system information and formats the current
 * path relative to the shell's home directory.
 */
void display_prompt();

#endif 
// LLM Generated Code Ends