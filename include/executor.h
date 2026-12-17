#ifndef EXECUTOR_H
#define EXECUTOR_H

#include <stddef.h>

#define MAX_ARGS 128
#define MAX_STAGES 128

typedef struct {
    char *args[MAX_ARGS];
    char **input_files;
    size_t num_input_files;
    char **output_files;
    size_t num_output_files;
    int append_mode;
} Command;

/**
 * @brief Executes a pipeline of one or more commands.
 *
 * @param commands An array of Command structs representing the pipeline.
 * @param num_commands The number of commands in the pipeline.
 * @param background A flag indicating whether to run the pipeline in the background.
 * @param full_cmd_str The original full command string for job control.
 */
void execute_pipeline(Command *commands, int num_commands, int background, const char *full_cmd_str);

int apply_redirections(const Command *cmd, int check_all_inputs);

#endif // EXECUTOR_H
