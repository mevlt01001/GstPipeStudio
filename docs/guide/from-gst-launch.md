# Bring a gst-launch command

Most pipelines on the web are written as a `gst-launch-1.0` command, like this one. Paste it, and you see it as boxes.

```sh
gst-launch-1.0 v4l2src ! videoconvert ! autovideosink
```

Copy it and press **Ctrl+V** in the window, or use **File > New from gst-launch**. The whole command may be copied,
with its `\` at the line ends and the name in front.

In a terminal:

```sh
gps-import --output webcam.conf "v4l2src ! videoconvert ! autovideosink"
```

No GStreamer at hand? The [viewer](https://mevlt01001.github.io/GstPipeStudio/view/) on the website draws a command in
your browser. What you type stays there.

## A command that does not work

It opens all the same. An element this computer lacks is there as a box, and **Problems** gives the command that installs it. Where two
elements do not fit, the link is there and Problems says why, with a button for what belongs between them.

## Links that come later

`decodebin`, `rtspsrc` and the demuxers make their outputs only when data arrives: they have to look into the file or ask the camera
first. To find them, the window plays the pipeline for a second, so bring only commands you trust. In a terminal
the option `--probe-ms 1000` of `gps-import` does the same. Without that, or when the file or the camera is not there, the links are taken from the
command itself; what is only a guess you are told, and the next check says when it turns out different.

## And back

**File > Copy as gst-launch** gives the command for what is on the canvas, to paste into a terminal. When it holds something private, a
camera's password for example, you are told what to take out before you show it to others. In a terminal: `gps-edit launch webcam.conf`. That
also gives the line GStreamer needs to find [elements of your own](own-element.md#in-other-programs).

## Show it to someone

**File > Copy a Link to It** makes a web address that draws the pipeline in any browser. The pipeline is in the address itself: nothing is
sent, and passwords are left out. Whoever has GstPipeStudio opens it with **File > New from gst-launch**, pasting the link in place of a
command. **File > Save as Picture** draws it into a file. In a terminal: `gps-edit share webcam.conf` and `gps-edit picture webcam.conf webcam.svg`.

## Reading a command

| Written | Means |
|---|---|
| `a ! b` | what `a` gives goes into `b` |
| `videotestsrc pattern=ball` | the element with a property set |
| `video/x-raw,width=640` between two `!` | only this format may pass; here it becomes a word on the link |
| `tee name=t … t. ! b` | a second branch that begins at the element named `t` |
| `mix.sink_1` | the pad `sink_1` of the element named `mix` |
