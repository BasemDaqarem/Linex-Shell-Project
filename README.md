<div align="center">

# 🐚 Custom UNIX Shell

### A C-based command-line shell built to explore operating-system internals

[![C](https://img.shields.io/badge/C-Systems_Programming-A8B9CC?logo=c&logoColor=black)](https://en.wikipedia.org/wiki/C_(programming_language))
[![GCC](https://img.shields.io/badge/GCC-Build-A42E2B?logo=gnu&logoColor=white)](https://gcc.gnu.org/)
[![OS](https://img.shields.io/badge/Operating_Systems-Processes_%7C_Redirection_%7C_Jobs-2F74C0)](#features)

</div>

---

## Overview

This project implements a small educational UNIX-style shell in **C**. It reads and parses user commands, executes built-in and external programs, supports file redirection, batch execution, and background jobs, and exposes a built-in help system.

Rather than wrapping existing shell commands behind a UI, the project focuses on the operating-system concepts behind command execution and process control.

---

## Features

- Interactive command prompt
- Built-in commands including `cd`, `cat`, `dir`, `echo`, `environ`, `pwd`, `pause`, `help`, and `exit`
- External program execution
- Input redirection with `<`
- Output redirection with `>` and append with `>>`
- Background execution using `&`
- Batch command execution from files
- Environment-variable handling
- Path handling for absolute, relative, and home-directory paths
- Built-in user manual and command-specific help

---

## What it demonstrates

This project gave me hands-on practice with core systems-programming concepts such as:

- command parsing,
- process creation and execution,
- foreground vs background jobs,
- file descriptors and redirection,
- environment variables,
- shell state,
- error handling,
- and low-level C program structure.

---

## Build

The repository includes a Makefile:

```bash
make
```

Equivalent GCC command:

```bash
gcc -Wall myshell.c utility.c -o myshell
```

Then run:

```bash
./myshell
```

---

## Example commands

```bash
pwd
cd /tmp
dir
echo Hello world > output.txt
cat output.txt
environ >> env.txt
some_program < input.txt > result.txt &
help cd
exit
```

---

## Project structure

```text
myshell.c      # Main shell entry point
myshell.h      # Shared declarations
utility.c      # Command parsing and shell functionality
makefile       # GCC build command
readme         # Original full command manual
```

---

## Why this project matters

Backend and security work often sits on top of operating-system behavior. Building a shell from C made concepts such as process execution, environment state, redirection, and background work much more concrete than simply using them from a high-level framework.

---

<div align="center">

Built as an Operating Systems / Systems Programming project by **Basem Daqarem and team**.

[GitHub Profile](https://github.com/BasemDaqarem)

</div>
