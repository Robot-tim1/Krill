#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>

#include "split_line.h"
#include "read_line.h"

#define TOK_BUFSIZE 64

static int krill_parse_line(token_state_t *state, const char *line);
static int krill_continue_prompt(token_state_t *state, repl_state_t *repl_state);
static int handle_pipe(token_state_t *state);
static int add_token(token_state_t *state);
static int handle_double_quotes(token_state_t *state);
static int handle_single_quotes(token_state_t *state);
static void set_redirection_file(token_state_t *state);
static void free_token_state(token_state_t *state);

command_t **krill_split_line(repl_state_t *repl_state, const char *line) {
    char **tokens = malloc(TOK_BUFSIZE * sizeof(char *));
    if (!tokens) {
        fprintf(stderr, "Krill: allocation error\n");
        return NULL;
    }
    tokens[0] = NULL;

    command_t *command = malloc(sizeof(command_t));
    if (!command) {
        fprintf(stderr, "Krill: allocation error\n");
        free(tokens);
        return NULL;
    }
    command->tokens = tokens;
    command->filename = NULL;
    command->redirection = 0;

    command_t **commands = malloc(TOK_BUFSIZE * sizeof(command_t *));
    if (!commands) {
        fprintf(stderr, "Krill: allocation error\n");
        free(tokens);
        free(command);
        return NULL;
    }
    commands[0] = NULL;

    token_state_t state = {
            .token = NULL,
            .command = command,
            .commands = commands,
            .token_bufsize = TOK_BUFSIZE,
            .tokens_bufsize = TOK_BUFSIZE,
            .command_bufsize = TOK_BUFSIZE,
            .token_position = 0,
            .word_position = 0,
            .command_position = 0,
            .is_double_quoted = false,
            .is_single_quoted = false,
            .redirection_parse = false
    };

    if (!krill_parse_line(&state, line)) {
        free_token_state(&state);
        return NULL;
    }

    if (state.is_double_quoted || state.is_single_quoted || (!state.token && state.redirection_parse) || (!state.token && !state.command->redirection && state.word_position == 0 && state.command_position != 0)) {
        char *temp = repl_state->prompt;
        repl_state->prompt = "> ";
        repl_state->secondary = true;
        bool has_error = false;
        
        if (!krill_continue_prompt(&state, repl_state)) {
            has_error = true;
        }
        
        repl_state->secondary = false;
        repl_state->prompt = temp;
        if (has_error) {
            free_token_state(&state);
            return NULL;
        }
    }

    if (state.token) {
        if (state.redirection_parse) {
            set_redirection_file(&state);
        } else {
            state.token[state.token_position] = '\0';
            state.command->tokens[state.word_position] = state.token;
            state.word_position++;
        }
    }

    state.command->tokens[state.word_position] = NULL;
    state.commands[state.command_position] = state.command;
    state.commands[state.command_position+1] = NULL;
    return state.commands;
}

static void free_token_state(token_state_t *state) {
    if (state->token) {
        free(state->token);
    }
    if (state->command) {
        for (int i = 0; state->command->tokens[i] != NULL; i++) {
            free(state->command->tokens[i]);
        }
        if (state->command->filename) {
            free(state->command->filename);
        }
        free(state->command->tokens);  
        free(state->command);
    }
    for (int i = 0; state->commands[i] != NULL; i++) {
        command_t *command = state->commands[i];
        for (int j = 0; command->tokens[j] != NULL; j++) {
            free(command->tokens[j]);
        }
        if (command->filename) {
            free(command->filename);
        }
        free(command->tokens);
        free(command);
    }
    free(state->commands);
}

static int krill_continue_prompt(token_state_t *state, repl_state_t *repl_state) {
    char *line;

    while (state->is_double_quoted || state->is_single_quoted || (!state->token && state->redirection_parse) || (!state->token && state->word_position == 0 && state->command_position != 0)) {
        line = krill_read_line(repl_state);
        if (!line) {
            return 0;
        }
        
        if (!krill_parse_line(state, line)) {
            free(line);
            return 0;
        }

        free(line);
    }
    return 1;
}

static int krill_parse_line(token_state_t *state, const char *line) {
    int line_position = 0;

    while (line[line_position] != '\0') {
        if (line[line_position] == '"' && !state->is_single_quoted) {
            line_position++;
            if (!handle_double_quotes(state)) {
                return 0;
            }
            continue;
        }

        if (line[line_position] == '\'' && !state->is_double_quoted) {
            line_position++;
            if (!handle_single_quotes(state)) {
                return 0;
            }
            continue;
        }

        if (isspace(line[line_position]) && !state->is_double_quoted && !state->is_single_quoted) {
            line_position++;
            if (!state->token) {
                continue;
            }
            if (state->redirection_parse) {
                set_redirection_file(state);
                continue;
            }
            if (!add_token(state)) {
                return 0;
            }
            continue;
        }

        if (line[line_position] == '|' && !state->is_double_quoted && !state->is_single_quoted) {
            line_position++;
            if (!handle_pipe(state)) {
                return 0;
            }
            continue;
        }

        if (line[line_position] == '>' && !state->is_double_quoted && !state->is_single_quoted) {
            line_position++;
            state->redirection_parse = true;
            if (line[line_position] == '>') {
                line_position++;
                state->command->redirection = REDIRECTION_APPEND;
                if (line[line_position] == '>') {
                    fprintf(stderr, "Krill: syntax error near unexpected token `>'\n");
                    return 0;
                }
            } else {
                state->command->redirection = REDIRECTION_OUT;
            }
            if (state->token) {
                add_token(state);
            }
            continue;
        }

        if (line[line_position] == '2' && line[line_position+1] == '>' && !state->is_double_quoted && !state->is_single_quoted) {
            line_position += 2;
            state->redirection_parse = true;
            if (line[line_position] == '>') {
                line_position++;
                state->command->redirection = REDIRECTION_ERROR_APPEND;
                if (line[line_position] == '>') {
                    fprintf(stderr, "Krill: syntax error near unexpected token `>'\n");
                    return 0;
                }
            } else {
                state->command->redirection = REDIRECTION_ERROR_OUT;
            }
            if (state->token) {
                add_token(state);
            }
            continue;
        }

        if (line[line_position] == '&' && line[line_position+1] == '>' && !state->is_double_quoted && !state->is_single_quoted) {
            line_position += 2;
            state->redirection_parse = true;
            if (line[line_position] == '>') {
                line_position++;
                state->command->redirection = REDIRECTION_BOTH_APPEND;
                if (line[line_position] == '>') {
                    fprintf(stderr, "Krill: syntax error near unexpected token `>'\n");
                    return 0;
                }
            } else {
                state->command->redirection = REDIRECTION_BOTH_OUT;
            }
            if (state->token) {
                add_token(state);
            }
            continue;
        }

        if (line[line_position] == '<' && !state->is_double_quoted && !state->is_single_quoted) {
            line_position++;
            state->redirection_parse = true;
            state->command->redirection = REDIRECTION_IN;
            if (line[line_position] == '>') {
                fprintf(stderr, "Krill: syntax error near unexpected token `>'\n");
                return 0;
            }
            if (line[line_position] == '<') {
                fprintf(stderr, "Krill: syntax error near unexpected token `<'\n");
                return 0;
            }
            if (state->token) {
                add_token(state);
            }
            continue;
        }

        if (!state->token) {
            state->token = malloc(state->token_bufsize);
            if (!state->token) {
                fprintf(stderr, "Krill: allocation error\n");
                return 0;
            }
        }

        state->token[state->token_position] = line[line_position];
        line_position++;
        state->token_position++;

        if (state->token_position + 1 >= state->token_bufsize) {
            state->token_bufsize += TOK_BUFSIZE;
            char *temp = realloc(state->token, state->token_bufsize);

            if (!temp) {
                fprintf(stderr, "Krill: allocation error\n");
                return 0;
            }
            state->token = temp;
        }
    }
    return 1;
}

static int handle_double_quotes(token_state_t *state) {
    if (state->is_double_quoted) {
        state->is_double_quoted = false;
        if (!state->token) {
            state->token = malloc(state->token_bufsize);
            if (!state->token) {
                fprintf(stderr, "Krill: allocation error\n");
                return 0;
            }
            if (!add_token(state)) {
                return 0;
            }
        }
    } else {
        state->is_double_quoted = true;
    }
    return 1;
}

static int handle_single_quotes(token_state_t *state) {
    if (state->is_single_quoted) {
        state->is_single_quoted = false;
        if (!state->token) {
            state->token = malloc(state->token_bufsize);
            if (!state->token) {
                fprintf(stderr, "Krill: allocation error\n");
                return 0;
            }
            if (!add_token(state)) {
                return 0;
            }
        }
    } else {
        state->is_single_quoted = true;
    }
    return 1;
}

static int add_token(token_state_t *state) {
    state->token[state->token_position] = '\0';
    
    state->command->tokens[state->word_position] = state->token;
    state->word_position++;
    state->command->tokens[state->word_position] = NULL;

    state->token = NULL;
    state->token_position = 0;
    state->token_bufsize = TOK_BUFSIZE;

    if (state->word_position + 1 >= state->tokens_bufsize) {
        state->tokens_bufsize += TOK_BUFSIZE;
        char **temp = realloc(state->command->tokens, state->tokens_bufsize * sizeof(char *));

        if (!temp) {
            fprintf(stderr, "Krill: allocation error\n");
            return 0;
        }
        state->command->tokens = temp;
    }
    return 1;
}

static void set_redirection_file(token_state_t *state) {
    if (state->command->filename) {
        free(state->command->filename);
    }
    
    state->token[state->token_position] = '\0';

    state->command->filename = state->token;

    state->token = NULL;
    state->token_position = 0;
    state->token_bufsize = TOK_BUFSIZE;

    state->redirection_parse = false;
}

static int handle_pipe(token_state_t *state) {
    if (state->token) {
        if (state->redirection_parse) {
            set_redirection_file(state);
        } else if (!add_token(state)) {
            return 0;
        }
    }

    if (state->command->tokens[0] == NULL || state->redirection_parse) {
        fprintf(stderr, "Krill: syntax error near unexpected token `|'\n");
        return 0;
    }

    state->commands[state->command_position] = state->command;
    state->command_position++;
    state->commands[state->command_position] = NULL;
    
    state->command = NULL;

    if (state->command_position + 1 >= state->command_bufsize) {
        state->command_bufsize += TOK_BUFSIZE;
        command_t **temp = realloc(state->commands, state->command_bufsize * sizeof(command_t *));

        if (!temp) {
            fprintf(stderr, "Krill: allocation error\n");
            return 0;
        }
        state->commands = temp;
    }

    state->tokens_bufsize = TOK_BUFSIZE;
    state->word_position = 0;

    char **tokens = malloc(state->tokens_bufsize * sizeof(char *));

    if (!tokens) {
        fprintf(stderr, "Krill: allocation error\n");
        return 0;
    }

    command_t *command = malloc(sizeof(command_t));
    if (!command) {
        fprintf(stderr, "Krill: allocation error\n");
        free(tokens);
        return 0;
    }
    command->tokens = tokens;
    command->filename = NULL;
    command->redirection = 0;
    state->command = command;

    return 1;
}