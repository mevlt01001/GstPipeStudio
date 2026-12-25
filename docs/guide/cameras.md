# Watch and record cameras

See a webcam or a network camera, record it, or do both at once. The commands on this page play examples that come with the program:
[take a copy of them](install.md#the-examples) first.

## A camera on this computer

```sh
gps-run examples/webcam.conf
```

`v4l2src` opens `/dev/video0`. Another camera: `gps-run examples/webcam.conf camera=/dev/video2`. `ls /dev/video*`
lists those that are there; many cameras have two, and the first gives the picture.

## A network camera

Most network cameras speak RTSP. The address is in the camera's manual or its web page and looks like
`rtsp://user:password@192.168.1.10:554/stream1`. Try it with VLC first; when VLC shows it, a pipeline does too.

```sh
gps-run examples/network-camera.conf address=rtsp://192.168.1.10/stream1
```

| You see | Do this |
|---|---|
| *Failed to connect* | Nobody answers there: the camera is off, or its address or port is wrong. Ask with `ping`, then with VLC. |
| *Nothing came from rtspsrc_0* | No answer: nothing has this address, or a firewall stands between. When VLC does show it, set `protocols=tcp` on `rtspsrc`. |
| *Unauthorized* | The address needs a name and a password, or they are wrong: `rtsp://user:password@…` |
| *No supported authentication protocol was found* | The camera answers, but does not know this stream: look at what comes behind the port in the address. |
| Grey smears after a while | Packets are lost. Set `protocols=tcp` on `rtspsrc`: a little later, but whole. |
| The picture is two seconds late | That is `latency` of `rtspsrc`: 2000 milliseconds when nobody sets it. `200` is a good value in a local network. |
| *… gives encoding-name H265, but … takes only encoding-name H264* | The camera sends H.265. Use `rtph265depay`, `h265parse` and `avdec_h265`. |

## Record without decoding

A camera's video is compressed already. Writing it down as it is costs almost nothing:

```sh
gps-run examples/network-camera-record.conf address=rtsp://192.168.1.10/stream1 'files=door-%05d.mp4'
```

`splitmuxsink` begins a new file every ten minutes (`max-size-time`, in nanoseconds), so that a power cut takes one file and not the day.

End a recording with Stop or Ctrl+C, not by killing the program: an MP4 gets its table of contents at the end and does not open without it.
With a slow encoder this can take a while: what it still holds is written first. Stop or Ctrl+C a second time cuts it off.

## Show and record at once

A `tee` gives each picture to several branches. **Every branch begins with a `queue`**, otherwise one branch waits for the other and
nothing moves. See [webcam-record](https://mevlt01001.github.io/GstPipeStudio/examples/webcam-record/).

## Videos that open everywhere

`x264enc` keeps the colours it is given, and phones and browsers refuse some of those kinds. Put `video/x-raw,format=I420` in front of it:
in the window, click the link and set **format** to `I420`.

## Passwords

A `.conf` holds the address as you wrote it. **Copy a Link to It**, **Save as Picture** and problem reports take the password out; the file
and **Copy as gst-launch** do not, so that they still play. To keep it out of the file, make the address a parameter and give it when you run.

A library made with **Export Shared Library** or `gps-ship` has to play too: a password in the pipeline can be read in it by anyone who gets
it, and you are told so when it is made. Take the password out of the `.conf` first, and let your program give the address.
