# Ending a session

This file has no `paths` frontmatter, so it loads in every session rather than when matching files are opened.

## The last message states how the session ended

- A session's last message ends with one of two lines, in bold, worded as here:
  - **SESSION COMPLETE — nothing is running and nothing is pending.** Only when both halves are true.
  - **SESSION NOT COMPLETE — waiting on: \<every pending item\>.** An answer, an OK, a run that has to finish. Each
    question follows that line, written out in full and ready to answer, so the message ends with the questions.
- Never end on a bare question, a "still running", or a status that has to be interpreted.
- A run left going on purpose, such as the CI run of a docs-only push, which is not waited on, does not hold the
  session open: the last message names it and says why it needs no wait.

## Nothing the session started outlives it

- Before the closing line, stop every process the session started that is no longer needed: background shells, wait
  loops and watchers, builds and test runs, editor instances, and background tasks, including a finished task still
  on the list. Then list the session's process tree (every descendant of the process running the session) and its
  background tasks again, and confirm that none is left.
- Stop a background process as soon as its job is done or dropped. The end of the session is the last check, not
  the only one.
- Processes the tools keep for themselves are not the session's, and they stay: language servers (`clangd`), MCP
  servers, `caffeinate`, and git's `fsmonitor--daemon`.
- Two traps have left shells running for hours:
  - A background command that reads stdin waits forever. A bare `cat` hung for 26 h during F.2.1 + F.2.2, and a
    `cat > <file>` with no input for 12 h during F.2.3 + F.3.1's fix round.
  - A wait loop with no deadline polls forever when what it waits for never happens: `until grep -q '^exit ' <log>`
    polled for 12 h for a build that never started, because the `cat` before it had hung. Every wait loop carries
    a timeout.
