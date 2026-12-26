# Krill
A POSIX-like shell written in C, built within a month.

Krill is a learning project started for fun, and is my [Bootdev](https://www.boot.dev/u/robottim) capstone project.

## Usage
Krill can be used as a basic shell for everyday activities.

## Quick Start
Download the prebuilt binary from **Releases** (compiled for WSL 2) and launch it from an existing shell. Krill is not intended as a login/default shell.

### Building from Source
```sh
git clone https://github.com/Robot-tim1/Krill.git && cd Krill
make
./bin/krill
```

## Features
- Reads user input by setting the terminal to raw mode and reads input byte by byte. 
- Cursor movement and line editing are supported, with support of multi-line commands that don't include newlines. 
- Supports shortcuts like Ctrl-U/K/Y and Ctrl-A/E
- Parses lines with a custom hand-rolled parser that supports parsing quotes, pipes and redirections. 
- Unfinished commands prompt a continuation prompt until the command is valid.
- Sets foreground group on command execution and sets pgid for each command. 
- Routes stdin, stderr and stdout on pipe or redirection and waits for all child processes to finish.

## Limitations
Below is a list of limitations and shortcuts taken during the development of Krill.

- Quote continuation adds a space instead of newline
- Multi-line commands break with newlines
- In a chain of redirections only the last is opened
- Both single and double quotes act like single quotes
- No support for escaping characters
- Only supports an interactive shell
- supports only a few built-ins

## Motivation
I always found C to be interesting and this shell project was an excuse for me to sink my teeth into it more deeply and to learn more about it, which I did plenty while working on it.

## Contributing
This repository is archived for learning and does not accept pull requests.
