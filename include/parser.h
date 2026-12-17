#ifndef PARSER_H
#define PARSER_H

typedef enum {
    TOKEN_NAME,     // e.g., "ls", "-l", "file.txt"
    TOKEN_PIPE,     // |
    TOKEN_BG,       // &
    TOKEN_SEQ,      // ;
    TOKEN_IN,       // <
    TOKEN_OUT,      // >
    TOKEN_APPEND,   // >>
    TOKEN_END       // End of the input string
} TokenType;

/* Return the token and its start, leaving cursor just after the token. */
TokenType next_token(const char **cursor, const char **start);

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
