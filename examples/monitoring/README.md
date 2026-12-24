# Live metrics examples

Open any `.conf` in GstPipeStudio, wait for validation, open **View → Live metrics**, and press **Start monitoring**. The table and canvas show every element; the graph compares all elements by default. Select one element for a focused graph. Stop monitoring before editing the graph.

- `01-live-baseline.conf`: a live source, a converter, a queue and a sink.
- `02-slow-stage.conf`: an `identity` that takes too long, behind a queue. The queue fills, the pictures wait in it and get older.
- `03-qos-drops.conf`: the same slow element before a sink that throws away what comes too late.
- `04-full-queue.conf`: the same slow element behind a queue that may throw pictures away (`leaky`). Nothing gets old, but
  more than half of the pictures are lost.

They need only GStreamer's test elements: no camera and no GPU.

On the command line:

```bash
gps-monitor examples/monitoring/04-full-queue.conf --timeout-ms 5000
```

In a terminal you see a table; a program that reads the output gets JSON lines (`--json` gives them in a terminal too). Each
line with `"type":"sample"` holds what passed in the last 250 ms, one entry an element. `null` means that the number is not
known, which is not the same as zero.

| Key | What it tells |
|---|---|
| `inputBuffers`, `outputBuffers` | How many buffers came in and went out. They may differ: an element may join or split them. |
| `processingMs` | How long the element worked: from a buffer coming in to the next one going out. Unknown for a source, a sink and a queue. |
| `pendingMs` | How long the buffer that is in the element has waited to go out. |
| `waitingMs` | Queues only: how long a buffer stayed in the queue. A long wait means that what comes after the queue is slow. |
| `queueMs` | Queues only: how much time of data the queue holds. |
| `lostBuffers` | Queues only: how many buffers the queue threw away because it was full. |
| `dropRatePercent`, `qosProcessed`, `qosDropped` | What the element itself reported as thrown away because it came too late (GStreamer's QoS messages). |
| `ageMs` | Live sources only: how long ago the buffers going out arrived from the source. What a camera and the network took before is not in it. |
