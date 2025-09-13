// LLM Generated Code Starts
#include "parser.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef enum {
    TOKEN_NAME,     // e.g., "ls", "-l", "file.txt"
    TOKEN_PIPE,     // |
    TOKEN_BG,       // &
    TOKEN_SEQ,      // ;
    TOKEN_IN,       // <
    TOKEN_OUT,      // >
    TOKEN_APPEND,   // >>
    TOKEN_INVALID,  // An unrecognized character
    TOKEN_END       // End of the input string
} TokenType;

typedef struct {
    TokenType type;
} Token;

typedef struct {
    char *cursor; // Current position in the input string
    Token current_token;
} Parser;

static void get_next_token(Parser *p);
static int parse_shell_cmd(Parser *p);
static int parse_cmd_group(Parser *p);
static int parse_atomic(Parser *p);

// --- Tokenizer ---

// Helper to check if a character is part of a valid "name" token.
static int is_valid_name_char(char c) {
    return c != '|' && c != '&' && c != '>' && c != '<' && c != ';';
}

// Moves the parser's cursor past any whitespace.
static void skip_whitespace(Parser *p) {
    while (*p->cursor && isspace((unsigned char)*p->cursor)) {
        p->cursor++;
    }
}

// The core tokenizer. It reads from the cursor and updates the parser's current_token.
static void get_next_token(Parser *p) {
    skip_whitespace(p);
    char *start = p->cursor;

    if (*start == '\0') {
        p->current_token.type = TOKEN_END;
        return;
    }
    if (strncmp(start, ">>", 2) == 0) {
        p->cursor += 2;
        p->current_token.type = TOKEN_APPEND;
        return;
    }
    char c = *start;
    if (c == '|' || c == '&' || c == ';' || c == '<' || c == '>') {
        p->cursor++;
        p->current_token.type = (c == '|') ? TOKEN_PIPE :
                                (c == '&') ? TOKEN_BG :
                                (c == ';') ? TOKEN_SEQ :
                                (c == '<') ? TOKEN_IN : TOKEN_OUT;
        return;
    }
    if (is_valid_name_char(c)) {
        while (*p->cursor && !isspace((unsigned char)*p->cursor) && is_valid_name_char(*p->cursor)) {
            p->cursor++;
        }
        p->current_token.type = TOKEN_NAME;
        return;
    }

    // If none of the above, it's an invalid token.
    p->current_token.type = TOKEN_INVALID;
}

// --- Recursive Descent Parser ---

// Parses an atomic command: name (name | input | output)*
static int parse_atomic(Parser *p) {
    if (p->current_token.type != TOKEN_NAME) return 0; // Must start with a name
    get_next_token(p);

    while (1) {
        if (p->current_token.type == TOKEN_NAME) {
            get_next_token(p); // Consume argument
        } else if (p->current_token.type == TOKEN_IN || p->current_token.type == TOKEN_OUT || p->current_token.type == TOKEN_APPEND) {
            get_next_token(p); // Consume redirection operator
            if (p->current_token.type != TOKEN_NAME) return 0; // Must be followed by a name
            get_next_token(p); // Consume filename
        } else {
            break; // No more valid tokens for an atomic command
        }
    }
    return 1;
}

// Parses a command group: atomic (| atomic)*
static int parse_cmd_group(Parser *p) {
    if (!parse_atomic(p)) return 0;

    while (p->current_token.type == TOKEN_PIPE) {
        get_next_token(p); // Consume '|'
        if (!parse_atomic(p)) return 0; // Must be followed by a valid atomic command
    }
    return 1;
}

// Parses the top-level command: cmd_group ((& | ;) cmd_group)* &?
static int parse_shell_cmd(Parser *p) {
    if (p->current_token.type == TOKEN_END) return 1; // Empty command is valid
    if (!parse_cmd_group(p)) return 0;

    while (p->current_token.type == TOKEN_SEQ || p->current_token.type == TOKEN_BG) {
        TokenType separator = p->current_token.type;
        get_next_token(p); // Consume ';' or '&'

        if (p->current_token.type == TOKEN_END) {
            // If it ends with ';', it's invalid. If it ends with '&', it's valid.
            return separator == TOKEN_BG;
        }

        if (!parse_cmd_group(p)) return 0; // Must be followed by a valid command group
    }
    return 1;
}

// --- Public Interface ---

// The main entry point for validation.
int is_valid_command(char *input) {
    Parser p;
    p.cursor = input;

    // A simple check for being only whitespace
    char *temp_cursor = input;
    while (*temp_cursor && isspace((unsigned char)*temp_cursor)) temp_cursor++;
    if (*temp_cursor == '\0') return 1;

    get_next_token(&p);

    if (!parse_shell_cmd(&p)) return 0;

    // After parsing, we must be at the end of the string.
    // If not, there was trailing invalid syntax.
    return p.current_token.type == TOKEN_END;
}
// LLM Generated Code Ends