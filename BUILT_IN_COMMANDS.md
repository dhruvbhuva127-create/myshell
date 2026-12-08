# MyShell — Built-in Commands

## 1. What Are Built-in Commands?

A built-in command is handled directly by the shell rather than being started as a separate external program. Some commands need to run inside the shell process because they affect the shell's own state.

This document introduces the commands listed in the initial MyShell project overview. Their exact syntax and implementation status must be verified against the C++ source code.

## 2. Commands in the Project Overview

### `cd` — Change Directory

Purpose: changes the current working directory.

Illustrative usage:

```text
MyShell> cd ..
```

A shell commonly handles `cd` internally because changing directory in a child process would not change the working directory of the parent shell.

### `pwd` — Print Working Directory

Purpose: displays the current working directory.

Illustrative usage:

```text
MyShell> pwd
```

### `echo` — Display Text

Purpose: prints the text supplied as arguments.

Illustrative usage:

```text
MyShell> echo Hello MyShell
Hello MyShell
```

### `ls` — List Directory Contents

Purpose: displays entries in a directory.

Illustrative usage:

```text
MyShell> ls
```

## 3. Things to Verify in the Implementation

When the source code is added, check:

- Whether all four commands are implemented.
- Whether `cd` supports an explicit path and any special cases.
- Whether `pwd` prints the expected directory.
- How `echo` handles spaces and multiple arguments.
- Whether `ls` supports a path argument or options.
- What happens when an invalid argument is supplied.

## 4. Testing Checklist

Use this checklist after building and running the actual program:

- [ ] Run `pwd` and check the displayed directory.
- [ ] Run `cd ..`, then run `pwd` again.
- [ ] Run `echo Hello MyShell`.
- [ ] Run `ls` and inspect the listed entries.
- [ ] Try an invalid path with `cd` and observe the error handling.

Do not mark a test complete until it has been run against the project executable.

## 5. Implementation Status

The commands above are documented as planned or listed project features. This document does not independently verify that they are implemented. Confirm behavior from the source code and actual test runs before describing them as completed features.
