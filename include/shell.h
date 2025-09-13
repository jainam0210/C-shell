//LLM Generated Code Starts
#ifndef SHELL_H
#define SHELL_H

/**
 * @brief Processes a single line of command input.
 *
 * This function takes a command string, validates it, tokenizes it, and
 * dispatches it to the appropriate handler (e.g., for intrinsics).
 *
 * @param line The command line string to process.
 * @param is_from_history A flag to prevent commands run via 'log execute'
 * from being added to the history again.
 */
void process_line(char *line, int is_from_history);

#endif 
//LLM Generated Code Ends