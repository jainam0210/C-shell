//LLM Generated Code Starts
#ifndef INTRINSICS_H
#define INTRINSICS_H

void handle_hop(char **args);
void handle_reveal(char **args);
void handle_log(int argc, char **args); 
void handle_activities(char **args);
void handle_ping(char **args);
void handle_fg(char **args);
void handle_bg(char **args);

void load_history();
void add_to_history(const char *command_line);
void save_history();
void clear_history_memory();

#endif 
//LLM Generated Code Ends