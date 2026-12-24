# Examples

Pipelines to open, play and change. In the window: **Help > Open an Example**. In a terminal:

```sh
gps-run examples/network-camera.conf address=rtsp://192.168.1.10/stream
```

They come with the program: [how to get your copy](../docs/guide/install.md#the-examples).

Each file begins with what it does and which parameters it takes. The website shows them as
[pictures](https://mevlt01001.github.io/GstPipeStudio/examples/).

| Cameras | |
|---|---|
| [webcam](webcam.conf) | See your webcam |
| [webcam-record](webcam-record.conf) | See your webcam and record it |
| [network-camera](network-camera.conf) | Watch a network camera |
| [network-camera-record](network-camera-record.conf) | Record a network camera |
| [picture-every-second](picture-every-second.conf) | Save a picture every second |
| [time-on-the-picture](time-on-the-picture.conf) | Write the time on the picture |

| Files | |
|---|---|
| [play-a-video](play-a-video.conf) | Play a video file |
| [smaller-video](smaller-video.conf) | Make a video smaller |
| [record-the-microphone](record-the-microphone.conf) | Record the microphone |

| Several pictures | |
|---|---|
| [four-in-one](four-in-one.conf) | Four pictures in one window |
| [picture-in-picture](picture-in-picture.conf) | A small picture inside a large one |

| Network | |
|---|---|
| [send-over-the-network](send-over-the-network.conf) | Send a picture to another computer |
| [receive-from-the-network](receive-from-the-network.conf) | Show a picture another computer sends |
| [live-on-a-web-page](live-on-a-web-page.conf) | Make a live stream for a web page |

| Measuring | |
|---|---|
| [find-the-slow-one](find-the-slow-one.conf) | Find out what is slow |

A test (`ctest -L examples`) checks all of them. A new one is welcome: begin it as the others do.
