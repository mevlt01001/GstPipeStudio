# Contributing

Thank you for helping. The most useful things, in this order:

1. **A pipeline that went wrong.** Open an [issue](https://github.com/mevlt01001/GstPipeStudio/issues/new/choose) with the `.conf`
   or the `gst-launch` line, what you expected and what you saw. `gps-doctor report` writes most of it for you. Take out
   passwords and addresses first.
2. **What you did not understand.** A word in the window, a step in the guide: that is a bug too.
3. **A device or a plugin** it works on, or does not.
4. **Code.**

## Changing code

[Working on GstPipeStudio](docs/development/README.md) says how to build and test. [Architecture](docs/development/architecture.md)
says where a change goes; [AGENTS.md](AGENTS.md) is the same in short, for people and for AI helpers.

- Say the problem in an issue before a large change.
- One change for one problem, small enough to read in one sitting.
- New or changed behaviour has a test. A command line can do what the window can.
- `scripts/lint.sh` and the tests pass.
- Whoever sends a change has read it and can explain it, also when an AI wrote it.

Your change is published under the [MIT licence](LICENSE).
