<p align="center"><img src="assets/logo/gstpipestudio.svg" alt="" width="84"></p>
<h1 align="center">GstPipeStudio</h1>
<p align="center"><b>GStreamer pipelines you can see.</b><br>
Put one together by dragging, get errors that name the right element, find the slow one, ship the result as a library.</p>
<p align="center">
<a href="https://mevlt01001.github.io/GstPipeStudio/">Website</a> ·
<a href="https://mevlt01001.github.io/GstPipeStudio/view/">Try the viewer</a> ·
<a href="docs/guide/README.md">Guide</a> ·
<a href="examples/README.md">Examples</a> ·
<a href="https://github.com/mevlt01001/GstPipeStudio/releases/latest">Download</a>
</p>

<p align="center"><img src="docs/media/film.webp" width="960" alt="A gst-launch line is pasted. The link that GStreamer refuses is red. One click puts videoconvert there, and the pipeline plays with its numbers in every box."></p>

*A line that GStreamer refuses is pasted, mended with one click and played.*

## What it does for you

- **Says where it does not fit.** After every change the pipeline is started unseen. GStreamer's "Internal data stream error" becomes
  *"videoscale_4 gives I420, but the link behind it asks for RGB. Put videoconvert behind videoscale_4."*
- **Finds the slow element.** While it plays, every box shows how long it works on a picture and how many pass.
- **Takes what you have.** Paste a `gst-launch-1.0` line and it is a drawing; copy a drawing and it is a line again.
- **Ships it.** Run the file with `gps-run`, use it as an element in any program, or export a [shared library for Python and C++](docs/guide/use-it.md#as-a-library).
- **Makes elements without C++.** Blocks or a few lines of script become a compiled GStreamer plugin.
- **Works with an AI.** Claude, Codex and others change the pipeline in your window over MCP, and check their own work with GStreamer.

It knows every element you have installed, NVIDIA DeepStream's too. Whatever the window can do, a [command](docs/guide/commands.md)
can do as well.

## Install

Ubuntu 22.04 and 24.04, on a PC or on ARM. Take the [newest package](https://github.com/mevlt01001/GstPipeStudio/releases/latest) for yours:

```sh
sudo apt install ./GstPipeStudio-22.04-x86_64.deb
gstpipestudio
```

[Which file is mine, and how to build it yourself](docs/guide/install.md). All you read here is about version 1.0; an older package lacks
most of these commands. There is no version for Windows or macOS.

## The first minute

In the window: [your first pipeline](docs/guide/first-pipeline.md), five minutes, no camera needed. In a terminal:

```sh
gps-import --output test.conf "videotestsrc ! videoconvert ! autovideosink"
gps-check test.conf      # would it play? if not, where and why
gps-run test.conf        # play it
gps-monitor test.conf    # measure every element
```

Your pipeline can stand in your README too: `gps-edit picture webcam-record.conf webcam.svg` drew this one, a webcam that is shown
and recorded at once.

<p align="center"><img src="docs/media/pipeline.svg" alt="A webcam that is shown and recorded at once, as a pipeline"></p>

## Help and helping

Something does not work, or a sentence was not clear? [Tell us](https://github.com/mevlt01001/GstPipeStudio/issues/new/choose);
`gps-doctor report` writes most of the report. To change the code, begin with [CONTRIBUTING.md](CONTRIBUTING.md) and
[Working on GstPipeStudio](docs/development/README.md).

GstPipeStudio is free under the [MIT licence](LICENSE). It is a project of its own, not part of GStreamer or NVIDIA.
