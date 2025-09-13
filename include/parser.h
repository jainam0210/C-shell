//LLM Generated Code Starts
#ifndef PARSER_H
#define PARSER_H

/**
 * @brief Validates if the given input command conforms to the shell's grammar.
 *
 * This function implements a parser that checks the user's command against
 * the context-free grammar specified in the project requirements. It handles
 * pipes, redirection, and sequential/background operators.
 *
 * @param input The raw command string entered by the user.
 * @return 1 if the command syntax is valid, 0 otherwise.
 */
int is_valid_command(char *input);

#endif 
//LLM Generated Code Ends