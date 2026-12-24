# Make an element of your own

When no element does what you need, make one. You do not have to know C++ or how GStreamer elements are built: you say what happens to a
picture, and GstPipeStudio writes the rest.

## 1. Begin

**Elements > New Custom Element**. Give it a name, choose what kind it is, and press **Create**:

| Kind | It gets | It gives |
|---|---|---|
| Video filter | a picture | the same picture, changed |
| Audio filter | sound | the same sound, changed |
| Transform | data of any kind | the same data, or none of it |
| Source | an empty buffer | what it writes into it |
| Sink | data | nothing: it keeps or sends it |

It opens in a tab of its own.

## 2. Say what it does

There are four views of one and the same C++ file. A change in one is a change in all.

- **Blocks**: pull blocks together. "when a frame comes", in it "for each pixel", in it "set red to 0": that is a finished element.
- **Script**: the same as text, in a small language that reads like Python:

  ```python
  on frame(f):
      for p in f.pixels():
          p.r = 0
  ```

- **Parts**: the C++ file cut into pieces. The ones that never change are locked and say what they are for; yours are open.
- **C++**: the whole file.

At the right, **What happens inside** follows a picture on its way through the element, step by step.

Mistakes are marked while you write, in words, and often with the correction to press.

## 3. Try it

**Build and try** compiles it and plays it on a moving test picture. You see before and after beside each other, and what changed:
"This changed 100 % of the picture. On average red went from 122 to 0 (0 is none, 255 is full)."

**Use it in a pipeline** puts it between a source and a window. From now on it is in the element list like any other.

## 4. Knobs

A **property** can be changed from outside, also while it plays. Add one under **Edit**, for example `amount` from 0 to 255, and use its
name:

```python
on frame(f):
    for p in f.pixels():
        p.r = clamp(p.r + amount, 0, 255)
```

## More

- [Everything the language knows](language.md): values kept from picture to picture, functions, lists, single pixels, detected objects.
- In a terminal: `gps-element`. All of this works there too.
- Your elements are in `~/.local/share/GstPipeStudio/gstpipestudio/plugins`, each with its source. They are ordinary GStreamer plugins:
  another computer needs only the `.so` file.
