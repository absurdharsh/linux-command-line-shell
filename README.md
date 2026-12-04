# linux-command-line-shell

A lightweight Linux command-line shell written in C.

## Project Structure

```text
.
├── Makefile
├── README.md
├── docs/
│   └── PBLreport1.pdf
├── include/
│   ├── executor.h
│   ├── parser.h
│   └── shell.h
└── src/
    ├── executor.c
    ├── main.c
    └── parser.c
```

## Build & Run

```sh
# Build the shell binary (./shell)
make

# Build and run
make run

# Build with debug symbols and Address/UndefinedBehavior sanitizers
make debug

# Clean object files or all build artifacts
make clean
make fclean
```

## Planned Features

- Interactive prompt with working directory display
- Command parsing with quoting and argument tokenization
- Built-in commands (`cd`, `pwd`, `exit`, `help`)
- External command execution (`fork` / `execvp` / `waitpid`)
- Pipelines (`|`) and I/O redirection (`<`, `>`, `>>`)
- Background execution (`&`) and basic signal handling
