# Your first pipeline

A GStreamer pipeline is a row of **elements**. One makes pictures or sound, some change them, the last one shows or keeps them. You
connect them, press Run, and it plays. This page makes one that shows a moving picture and turns it grey. No camera is needed.

## 1. Begin with a test picture

Open GstPipeStudio and press **Start with a test picture** in the empty canvas. Three boxes appear:

| Box | What it does |
|---|---|
| `videotestsrc` | makes a test picture, 30 times a second |
| `videoconvert` | turns it into a format the window can show |
| `autovideosink` | shows it in a window |

The dots at the edges of a box are its **pads**: data goes in at the left and comes out at the right. A link joins an output with an input.

Hold **Ctrl** and turn the wheel: over the pipeline it comes nearer or goes away; anywhere else all text and buttons grow or shrink. **Edit >
Settings** has that size too.

## 2. Run it

Press **Run** (Ctrl+Enter). A window with the moving picture opens. While it plays, every box says how long it works on a picture and how
many pass each second. **Stop** ends it.

## 3. Put something in between

Take **videobalance** from the list at the left (type `balance` in its search) and drop it on the link behind `videotestsrc`. The link
opens and the new box sits inside it.

Click the box. Its properties appear at the right. Set **saturation** to `0` and press Run again: the picture is grey.

> Every change is checked in the background: the pipeline is started without showing anything, and what flows between the boxes is written
> on the links, for example `320×240 BGRx 30 fps`: size, colours and speed. When something does not fit, **Problems** below says what and where.

## 4. Save it

Press **Ctrl+S** and call it `grey.conf`. That is a small text file, and it plays without the window too. In a terminal, in the folder you
saved it in:

```sh
gps-run grey.conf
```

## Next

- The **+** at a free output lists only the elements that fit there. It is the quickest way to go on.
- [Bring a gst-launch command](from-gst-launch.md) you already have.
- **Help > Open an Example** has pipelines for cameras, recording and the network.
