# Bring a gst-launch command

Most pipelines on the web are written as a command:

```sh
gst-launch-1.0 v4l2src ! videoconvert ! autovideosink
```

To see one as boxes, copy it and press **Ctrl+V** in the window, or use **File > New from gst-launch**. The whole command may be copied,
with its `\` at the line ends and the name in front.

In a terminal:

```sh
gps-import --output webcam.conf "v4l2src ! videoconvert ! autovideosink"
```

No GStreamer at hand? The [viewer](../view/) on this site draws a command in your browser. What you type stays there.

## Links that come later

`decodebin`, `rtspsrc` and the demuxers make their outputs only when data arrives: they have to look into the file or ask the camera
first. To find them, an import plays the pipeline for a second. When the file or the camera is not there, the links are taken from the
command itself, and the next check tells you when they turn out different.

## And back

**File > Copy as gst-launch** gives the command for what is on the canvas, to paste into a terminal, a forum or a bug report. Passwords in
camera addresses are taken out. In a terminal: `gps-edit launch webcam.conf`.

## Reading a command

| Written | Means |
|---|---|
| `a ! b` | what `a` gives goes into `b` |
| `videotestsrc pattern=ball` | the element with a property set |
| `video/x-raw,width=640` between two `!` | only this format may pass; here it becomes a word on the link |
| `tee name=t … t. ! b` | a second branch that begins at the element named `t` |
| `mix.sink_1` | the pad `sink_1` of the element named `mix` |
