# The words

The words of GStreamer, one sentence each, the most needed first.

| Word | Means |
|---|---|
| **Element** | One box: it makes, changes or takes data. |
| **Pipeline** | Elements in a row, from where the data begins to where it ends. |
| **Pad** | The point on a box where data goes in (*sink*) or out (*src*). |
| **src** | "Source": the side data comes out of. |
| **sink** | The side data goes into. A *sink element* is where it ends: a window, a file. |
| **Link** | The line from an output to an input. |
| **Buffer** | One piece of data on its way: a picture, or a bit of sound. |
| **Caps** | The kind of data a pad gives or takes, for example `video/x-raw, format=I420, width=640`. |
| **Negotiation** | How two pads agree on caps before anything flows. *Not negotiated* means that they found nothing in common. |
| **Property** | A setting of an element. |
| **Parameter** | A property you gave a name, so that it can be set from outside. |
| **Factory** | The kind of an element (`videoconvert`); the element itself has a name of its own (`videoconvert_1`). |
| **Plugin** | A file with one or more elements in it. |
| **Bin** | Several elements that look like one. |
| **Template** | A pipeline saved to be used as one box in others. |
| **Live** | Data that comes in its own time and does not wait: a camera, a microphone. |
| **Latency** | How late something is shown, on purpose or not. |
| **Clock** | What says when each picture is due. |
| **EOS** | "End of stream": nothing more will come. |
| **Request pad** | One that is made when you ask for it: each branch of a `tee`. |
| **Sometimes pad** | One that comes when the element knows what is in the data: `decodebin`. |
| **I420, NV12** | Ways to keep a picture with less colour than brightness: small, and what cameras and encoders like. |
| **RGBA** | Red, green, blue and transparency for each pixel: large and simple. |
| **Codec** | A way to make video or sound small: H.264, VP9, AAC. |
| **Container** | The file around it: MP4, Matroska, MPEG-TS. |
| **Muxer, demuxer** | Puts picture and sound into one stream, and takes them apart. |
| **Parser** | Finds where each picture begins in compressed data (`h264parse`). |
| **NVMM** | Memory on an NVIDIA graphics card. |
| **MCP** | The way an AI helper talks to programs. |
