# The element language

A small language for what an element does. It reads like Python and becomes C++; you can look at the C++ it makes at any time. Lines that
belong together are indented by four spaces.

## The beginning

Each kind of element has one line that says when the work is done:

| Kind | Line | It gets |
|---|---|---|
| Video filter | `on frame(f):` | a picture `f` |
| Audio filter | `on samples(a):` | a piece of sound `a` |
| Transform | `on buffer(b):` | a buffer `b`, which then goes on |
| Source | `on buffer(b):` | an empty buffer `b`, which then goes out |
| Sink | `on buffer(b):` | a buffer `b`, which ends here |

The names in brackets are yours: `on frame(picture):` is as good.

## Pictures

```python
on frame(f):
    for p in f.pixels():
        p.r = 255 - p.r
```

| Written | Means |
|---|---|
| `f.width`, `f.height` | the picture's size |
| `f.pixels()` | all its pixels, one after the other |
| `p.r`, `p.g`, `p.b` | how much red, green, blue: 0 to 255 |
| `p.x`, `p.y` | where the pixel is, from the left top |
| `f.pixel(x, y)` | the pixel at a place, to read and to set |
| `f.original(x, y)` | the pixel as it was before you changed anything. Use it for a mirror, a blur or edges |

A mirror:

```python
on frame(f):
    for p in f.pixels():
        p.r = f.original(f.width - 1 - p.x, p.y).r
        p.g = f.original(f.width - 1 - p.x, p.y).g
        p.b = f.original(f.width - 1 - p.x, p.y).b
```

## Sound

```python
on samples(a):
    for s in a.samples():
        s.value = s.value * 0.5
```

| Written | Means |
|---|---|
| `a.samples()` | every sample of this piece, one after the other |
| `s.value` | how loud it is just then: -1 to 1 |
| `s.channel`, `s.index` | which channel it belongs to, and its place in the piece |
| `a.channels`, `a.rate`, `a.count` | how many channels, how many samples a second, how many in this piece |

## Data of any other kind

```python
on buffer(b):
    if b.size > 1000000:
        drop
```

`b.size` is in bytes; `b.pts` is when it is to be shown and `b.duration` how long, in nanoseconds. `drop` throws the buffer away. In a source,
`b.index` counts the buffers from 0 and `stop` ends the stream.

## What a detector found

Behind `nvinfer`, or any element that marks regions in a picture:

```python
on frame(f):
    for o in f.objects():
        if o.label == "person" and o.confidence > 0.5:
            for p in o.pixels():
                p.r = 0
                p.g = 0
                p.b = 0
```

An object has `label`, `confidence` (0 to 1), `id` (after a tracker), `left`, `top`, `width`, `height` and `source` (which camera).
`f.found` is how many there are.

## Values and functions

```python
count = 0

def dark(p):
    p.r = p.r / 4
    p.g = p.g / 4
    p.b = p.b / 4

on frame(f):
    count += 1
    if count % 30 < 15:
        for p in f.pixels():
            dark(p)
```

- What stands at the left edge above the work is **kept** from one picture to the next. Each element in a pipeline keeps its own.
- A name inside the work begins anew each time.
- A property `my-gain` is read as `my_gain`.
- A function can be given a pixel, a sample, a picture, a number, a text or a list. It cannot call itself.

## Lists

`seen = []`, `last = [0, 0]`. Then `seen.append(v)`, `seen.pop(0)`, `seen.clear()`, `seen[0]`, `seen[-1]`, `len(seen)`, `sum`, `min`, `max`,
`v in seen`, `for one in seen:`. All values of a list are of one kind. A place that is not there reads as 0 or an empty text.

## The rest

| | |
|---|---|
| Deciding | `if`, `elif`, `else`, `and`, `or`, `not` |
| Repeating | `for i in range(10):`, `while …:`, `break`, `continue` |
| Calculating | `+ - * / // %`, `clamp(v, lowest, highest)`, `min`, `max`, `abs`, `int`, `float`, `round`, `sqrt` |
| Ending | `return` ends the work on this picture |
| Looking | `print(a, b)` writes to the terminal, `log(a, b)` to GStreamer's log |
| Notes | `# a note` |

## C++ in between

```python
on frame(f):
    cpp:
        // a white line at the top
        std::fill_n(frame.row(0, 0), frame.planeStride(0), 255);
```

Lines under `cpp:` go into the file as they are. What they need is included under **Parts > includes**, here `#include <algorithm>`.

## What it does not do

Pictures in NVIDIA's memory (put `nvvideoconvert` before it), lists in lists, and changing what a detector found. For these, write C++.
