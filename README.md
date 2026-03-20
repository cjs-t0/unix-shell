# Unix Shell

## Overview

This project is a small Unix-style shell written in C. It reads command lines,
parses simple shell syntax and launches child processes using standard Unix
system calls such as `fork`, `execvp`, `pipe`, `dup2` and `waitpid`.

The implementation focuses on core shell mechanics rather than full POSIX shell
compatibility. It is designed to demonstrate:

- process creation and replacement
- I/O redirection
- pipelines
- built-in commands handled in the parent shell
- command batching
- subshell execution

## Features

- Prompt showing the current working directory
- Execution of external programs via `execvp`
- Built-in `exit`
- Built-in `cd`
- Support for `cd -` using the last working directory
- Input redirection with `<`
- Output redirection with `>`
- Output append redirection with `>>`
- Pipelines with `|`
- Multiple commands on one line with `;`
- Subshell execution with parentheses
- Parenthesis-aware splitting so pipes and batches inside subshells are not
  split at the wrong level

## Project Structure

- [s3.c](/home/charliejsampson/projects/softwaresystems_clean/unix_shell/s3.c)  
  Core shell logic, parsing, launching programs, redirection, pipelines,
  batching and subshell support
- [s3main.c](/home/charliejsampson/projects/softwaresystems_clean/unix_shell/s3main.c)  
  Program entry point and read-eval loop
- [s3.h](/home/charliejsampson/projects/softwaresystems_clean/unix_shell/s3.h)  
  Shared constants, data types and function declarations

## Build

```bash
gcc -Wall -Wextra -pedantic s3.c s3main.c -o s3
```

## Run

```bash
./s3
```

You should then see a prompt of the form:

```text
[/current/path s3]$
```

## Supported Syntax

### External Commands

```bash
ls -l
echo hello
grep main s3.c
```

### Built-In Commands

Exit the shell:

```bash
exit
```

Change directory:

```bash
cd /tmp
cd
cd -
```

### Redirection

Read from a file:

```bash
sort < input.txt
```

Write to a file:

```bash
ls > listing.txt
```

Append to a file:

```bash
echo done >> log.txt
```

### Pipelines

```bash
cat file.txt | grep error | wc -l
```

### Batch Commands

```bash
pwd; whoami; date
```

### Subshells

```bash
(cd /tmp; pwd)
pwd
```

The subshell runs in a child process, so directory changes inside it do not
affect the parent shell.

## Implementation Notes

The shell is organised around a few key steps:

- read a raw command line
- decide whether it is a batch, built-in, pipeline, redirection case or
  subshell
- tokenise the command into `argv`-style arrays
- fork child processes as needed
- use `dup2` to connect redirected files or pipe ends
- wait for children to complete

Some design choices are particularly important:

- `cd` runs in the parent process because changing directory in a child would
  not affect the shell itself
- pipelines are launched stage by stage with `pipe`, `fork` and `dup2`
- subshells get their own copy of the last working directory state
- parsing honours parenthesis depth so `|` and `;` inside subshells are not
  split too early

## Limitations

This is an educational shell rather than a full production shell. In
particular:

- tokenisation is simple whitespace splitting
- quoted strings are not handled specially
- globbing and wildcard expansion are not implemented
- background jobs are not implemented
- environment-variable expansion is not implemented
- advanced shell syntax such as conditionals and loops is not implemented