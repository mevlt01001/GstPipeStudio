# Security

Write to **mevlutbasaran01@gmail.com**, or use GitHub's **Security > Report a vulnerability**. Please do not open a public issue.
Fixes go into the newest release.

What to know before opening a file someone sent you:

- **A pipeline can read files, open devices and use the network**, as a `gst-launch` command can. Opening a `.conf` checks it, and
  a check starts its elements. A check never writes to a file.
- **A custom element is native code.** Building or installing one runs it on your computer.
- **An AI client** works through `gps-mcp`: it edits the pipeline in front, checks it, plays it and builds elements. It cannot save over a
  file you changed, or save anything but a `.conf` in a new place. Everything it asks is written to a record you can read
  (**View > AI Activity**).
