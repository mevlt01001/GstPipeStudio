# Product scope

GstPipeStudio is for people who build real-time GStreamer and DeepStream pipelines. Everything in it serves one of five jobs:

1. **Build** a pipeline: elements found, linked and set, by hand, from a `gst-launch` command or by an AI client.
2. **Understand** it: what does not fit and why, what flows on each link, which element is slow, where pictures are lost.
3. **Extend** it: an element of one's own, from blocks, a script or C++ (`sdk/element`).
4. **Ship** it: a library other programs load (`sdk/runtime`), a file others can open.
5. **Show** it: a picture, a text or a link that explains a pipeline to someone else.

What does not serve one of them does not come in. In particular:

- No end-user application for one trade (a broadcaster's console, a surveillance wall): export the pipeline and let that
  application load it.
- No training of models, no timeline editing of video.
- No cloud, account or tracking: everything works on the user's computer, without a network.
- The block studio for custom elements is complete: bugs are fixed, new blocks need a user who asked for them.
