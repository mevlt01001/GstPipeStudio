# Security

Write to **mevlutbasaran01@gmail.com**, or use GitHub's **Security > Report a vulnerability**. Please do not open a public issue.
Fixes go into the newest release.

What to know before opening a file someone sent you:

- **A pipeline can read files, open devices and use the network**, as a `gst-launch` command can, and a check starts it for a moment:
  its cameras, its connections, and the libraries its properties name. The window does not start anything from a file that is new on this
  computer until you press Check.
- **A check writes none of the pipeline's files** and sends nothing from its outputs: what would write or send is held back. An add-on
  may do in its own code what it wants. One file is made on purpose: the model `nvinfer` prepares for your graphics card at the first check.
- **A custom element is native code.** Building or installing one runs it on your computer.
- **An AI client** works through `gps-mcp`: it edits the pipeline in front, checks it, plays it and builds elements. So it can do what you
  could do with GStreamer: a pipeline it plays writes the files its sinks name. Going over a file that is there needs an `overwrite` of its
  own, which it is told to ask you about, but nothing makes it ask. Connect only a client you trust. Everything it does is written to a
  record you can read (**View > AI Activity**).
