# Work with NVIDIA DeepStream

DeepStream is NVIDIA's set of GStreamer elements for finding things in video on the graphics card. GstPipeStudio knows them as any others: it
lists them, checks them, measures them, and marks them green.

## What you need

- An NVIDIA graphics card with its driver (`nvidia-smi` shows it).
- DeepStream itself, from [NVIDIA](https://docs.nvidia.com/metropolis/deepstream/dev-guide/). GstPipeStudio does not contain it.
- A model. DeepStream comes with samples in `/opt/nvidia/deepstream/deepstream/samples`.

Is it there? `gps-inspect element nvinfer` shows the pads and properties of the element that runs a model, or says that it is not installed
and where it comes from. `gps-inspect list --domain deepstream` names all of NVIDIA's elements on this computer; some of them, such as
`nvh264enc`, are there without DeepStream.

| DeepStream | Ubuntu |
|---|---|
| 6.4 to 7.1 | 22.04 |
| 8.0 and newer | 24.04 |

## The usual row

```
camera → decoder → nvstreammux → nvinfer → nvtracker → nvdsosd → window
```

| Element | What it does |
|---|---|
| `nvurisrcbin`, `nvv4l2decoder` | open a camera or file on the card |
| `nvstreammux` | puts pictures of several cameras into one batch, which the model takes at once |
| `nvinfer` | finds things with a model. `config-file-path` names the model |
| `nvtracker` | follows each thing from picture to picture and numbers it |
| `nvdsosd` | draws the boxes and names |
| `nvmultistreamtiler` | puts all cameras into one picture |
| `nvvideoconvert` | another format or size, and the way between the card's memory and the computer's |

## Four things to know

**The first check takes long.** `nvinfer` turns the model into one for your card (TensorRT) the first time: minutes, not seconds. A check
gives it ten. Afterwards it is kept beside the model.

**Two kinds of memory.** Pictures on the card have `memory:NVMM` in their format. An ordinary element cannot read them, and an ordinary
picture does not enter `nvinfer`. Put `nvvideoconvert` where one becomes the other.

**The model sets the pace.** When it is too slow, `interval=1` on `nvinfer` looks at every second picture only, and the tracker fills the gaps.
[Find what is slow](slow.md) shows whether that is where the time goes.

**Leave `src-crop` of `nvvideoconvert` alone unless you cut.** Set to `0:0:0:0`, its own default, it loses the place of everything
`nvinfer` found (DeepStream 6.4): labels stay, boxes do not.

## Do something with what was found

Behind `nvinfer`, an [element of your own](own-element.md) reads every object with a few lines or blocks:

```python
on frame(f):
    for o in f.objects():
        if o.label == "person" and o.confidence > 0.5:
            print("someone is at", o.left, o.top)
```

It works on pictures in the computer's memory: `nvinfer`, then `nvvideoconvert`, then yours.

You can build and try it without a model: **Build and try** pretends that two persons and a car are in the picture.
