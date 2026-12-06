#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>

#include "split_line.h"
#include "read_line.h"

#define TOK_BUFSIZE 64

static int krill_parse_line(token_state_t *state, const char *line);
static int krill_continue_quotes(token_state_t *state, repl_state_t *repl_state);
static int krill_continue_pipe(token_state_t *state, repl_state_t *repl_state);
static int handle_pipe(token_state_t *state);
static int add_token(token_state_t *state);
static void free_token_state(token_state_t *state);

char ***krill_split_line(repl_state_t *repl_state, const char *line) {
    char **tokens = malloc(TOK_BUFSIZE * sizeof(char *));

    if (!tokens) {
        fprintf(stderr, "Krill: allocation error\n");
        return NULL;
    }
    tokens[0] = NULL;

    char ***commands = malloc(TOK_BUFSIZE * sizeof(char **));

    if (!commands) {
        fprintf(stderr, "Krill: allocation error\n");
        free(tokens);
        return NULL;
    }
    commands[0] = NULL;

    token_state_t state = {
            .token = NULL,
            .tokens = tokens,
            .commands = commands,
            .token_bufsize = TOK_BUFSIZE,
            .tokens_bufsize = TOK_BUFSIZE,
            .command_bufsize = TOK_BUFSIZE,
            .token_position = 0,
            .word_position = 0,
            .command_position = 0,
            .is_double_quoted = false,
            .is_single_quoted = false
    };

    if (!krill_parse_line(&state, line)) {
        free_token_state(&state);
        return NULL;
    }

    if (state.is_double_quoted || state.is_single_quoted || (!state.token && state.word_position == 0 && state.command_position != 0)) {
        char *temp = repl_state->prompt;
        repl_state->prompt = "> ";
        repl_state->secondary = true;
        bool has_error = false;
        
        while (state.is_double_quoted || state.is_single_quoted || (!state.token && state.word_position == 0 && state.command_position != 0)) {
            if (state.is_double_quoted || state.is_single_quoted) {
                if (!krill_continue_quotes(&state, repl_state)) {
                    has_error = true;
                    break;
                }
            }
            if (!state.token && state.word_position == 0 && state.command_position != 0) {
                if (!krill_continue_pipe(&state, repl_state)) {
                    has_error = true;
                    break;
                }
            }
        }
        
        repl_state->secondary = false;
        repl_state->prompt = temp;
        if (has_error) {
            free_token_state(&state);
            return NULL;
        }
    }

    if (state.token) {
        state.token[state.token_position] = '\0';
        state.tokens[state.word_position] = state.token;
        state.word_position++;
    }

    state.tokens[state.word_position] = NULL;
    state.commands[state.command_position] = state.tokens;
    state.commands[state.command_position+1] = NULL;
    return state.commands;
}

static void free_token_state(token_state_t *state) {
    if (state->token) {
        free(state->token);
    }
    if (state->tokens) {
        for (int i = 0; state->tokens[i] != NULL; i++) {
            free(state->tokens[i]);
        }
        free(state->tokens);
    }
    for (int i = 0; state->commands[i] != NULL; i++) {
        for (int j = 0; state->commands[i][j] != NULL; j++) {
            free(state->commands[i][j]);
        }
        free(state->commands[i]);
    }
    free(state->commands);
}

static int krill_continue_quotes(token_state_t *state, repl_state_t *repl_state) {
    char *line;
    repl_state->add_space = true;

    if (!state->token) {
        state->token = malloc(state->token_bufsize);
        if (!state->token) {
            fprintf(stderr, "Krill: allocation error\n");
            return 0;
        }
    }

    state->token[state->token_position] = ' ';
    state->token_position++;
    while (state->is_double_quoted || state->is_single_quoted) {
        line = krill_read_line(repl_state);
        if (!line) {
            return 0;
        }
        if (!krill_parse_line(state, line)) {
            free(line);
            return 0;
        }
        if ((state->is_double_quoted || state->is_single_quoted) && line[0] != '\0') {
            state->token[state->token_position] = ' ';
            state->token_position++;
        }
        free(line);
    }

    repl_state->add_space = false;
    return 1;
}

static int krill_continue_pipe(token_state_t *state, repl_state_t *repl_state) {
    char *line;
    repl_state->add_space = true;

    while (!state->token && state->word_position == 0 && state->command_position != 0) {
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

    repl_state->add_space = false;
    return 1;
}

static int krill_parse_line(token_state_t *state, const char *line) {
    int line_position = 0;

    while (line[line_position] != '\0') {
        if (line[line_position] == '"' && !state->is_single_quoted) {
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
            line_position++;
            continue;
        }

        if (line[line_position] == '\'' && !state->is_double_quoted) {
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
            line_position++;
            continue;
        }

        if (isspace(line[line_position]) && !state->is_double_quoted && !state->is_single_quoted) {
            line_position++;
            if (!state->token) {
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

static int add_token(token_state_t *state) {
    state->token[state->token_position] = '\0';
    
    state->tokens[state->word_position] = state->token;
    state->word_position++;
    state->tokens[state->word_position] = NULL;

    state->token = NULL;
    state->token_position = 0;
    state->token_bufsize = TOK_BUFSIZE;

    if (state->word_position + 1 >= state->tokens_bufsize) {
        state->tokens_bufsize += TOK_BUFSIZE;
        char **temp = realloc(state->tokens, state->tokens_bufsize * sizeof(char *));

        if (!temp) {
            fprintf(stderr, "Krill: allocation error\n");
            return 0;
        }
        state->tokens = temp;
    }
    return 1;
}

static int handle_pipe(token_state_t *state) {
    if (state->token) {
        if (!add_token(state)) {
            return 0;
        }
    }

    if (state->tokens[0] == NULL) {
        fprintf(stderr, "Krill: syntax error near unexpected token `|'\n");
        return 0;
    }

    state->commands[state->command_position] = state->tokens;
    state->command_position++;
    state->commands[state->command_position] = NULL;
    
    state->tokens = NULL;

    if (state->command_position + 1 >= state->command_bufsize) {
        state->command_bufsize += TOK_BUFSIZE;
        char ***temp = realloc(state->commands, state->command_bufsize * sizeof(char **));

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

    state->tokens = tokens;
    return 1;
}