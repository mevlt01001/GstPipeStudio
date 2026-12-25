# Install it

GstPipeStudio runs on Ubuntu 22.04 and 24.04, on ordinary PCs (x86_64) and on ARM (aarch64, for example an NVIDIA Jetson).

## The package

Take the file for your Ubuntu from the [newest release](https://github.com/mevlt01001/GstPipeStudio/releases/latest) and install it:

```sh
sudo apt install ./GstPipeStudio-22.04-x86_64.deb
gstpipestudio
```

This guide is about version 1.0. An older package lacks most of the commands in it; the release's page says which version it has.

`apt` brings GStreamer and its usual elements with it. The program itself carries the Qt it needs, so nothing else changes on your computer.

| Your computer | The file |
|---|---|
| Ubuntu 22.04, PC | `GstPipeStudio-22.04-x86_64.deb` |
| Ubuntu 24.04, PC | `GstPipeStudio-24.04-x86_64.deb` |
| Ubuntu 22.04, ARM | `GstPipeStudio-22.04-aarch64.deb` |
| Ubuntu 24.04, ARM | `GstPipeStudio-24.04-aarch64.deb` |

`lsb_release -r` tells your Ubuntu, `uname -m` the kind of computer. Debian and Mint often take the file of the Ubuntu they are built on;
we do not test that.

> apt may say *Download is performed unsandboxed as root*. That is a note, not an error: it could not hand the file in your home folder to
> its own helper, and read it itself.

## Is everything there?

```sh
gps-doctor check
```

It says whether pipelines can play here, what is missing, and the command that installs it.

## The examples

Pipelines for cameras, files and the network come with the program. In the window: **Help > Open an Example**. For the terminal, take a copy
of them into the folder you are in, where you can also change them:

```sh
cp -r /usr/share/gstpipestudio/examples .
gps-check examples/four-in-one.conf
```

The commands in this guide play them from there. `gps-edit examples` says what each one does and which parameters it takes.

## Take it off again

```sh
sudo apt remove gstpipestudio
```

Your pipelines stay where you saved them. Your own elements, templates and settings are in `~/.local/share/GstPipeStudio`,
`~/.local/state/GstPipeStudio` and `~/.config/GstPipeStudio`; delete these folders if you do not want them any more.

## Without installing

- The [viewer](https://mevlt01001.github.io/GstPipeStudio/view/) shows a pipeline in your browser. It cannot play one.
- To build it yourself, see [Working on GstPipeStudio](../development/README.md). The command line programs need no Qt and are built in
  a few minutes.
