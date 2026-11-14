# Models

Model weights are not committed. Export them once with Python; the app itself is pure C++.

## yolov8n (ONNX)

```sh
conda create -n behind-you-export python=3.11 -y
conda activate behind-you-export
pip install ultralytics
```

```python
from pathlib import Path

from ultralytics import YOLO

model = YOLO("yolov8n.pt")
# imgsz is [height, width]. Ultralytics always writes yolov8n.onnx, so each export is renamed
# before the next one would overwrite it.
for height, width in [(256, 416), (384, 640), (640, 640)]:
    exported = Path(model.export(format="onnx", imgsz=[height, width], opset=12, simplify=True))
    exported.replace(exported.with_name(f"yolov8n_{height}x{width}.onnx"))
```

This writes `yolov8n_256x416.onnx`, `yolov8n_384x640.onnx` and `yolov8n_640x640.onnx` next to
`yolov8n.pt`.

Put the files in this folder. The app uses `yolov8n_256x416.onnx` by default; pick another with
`--model <path>`. The input size is read from the model, so any static export whose sides are
multiples of 32 works.

Measured on the target laptop (i5-9300H, 1280×720 camera frames, OpenCV DNN on the CPU with
8 threads; the app runs 1 thread, which takes ~50 ms for the default model):

| Model | Inference per frame | Notes |
|---|---|---|
| `yolov8n_256x416.onnx` | ~29 ms | Default. 16:9, so almost no padding; weakest on distant people |
| `yolov8n_384x640.onnx` | ~59 ms | 16:9, same detail as 640×640 for a 16:9 frame |
| `yolov8n_640x640.onnx` | ~107 ms | 44% of a 16:9 frame's input is padding; misses the 15 FPS target |

The output tensor is `[1, 84, N]`: 4 box values (cx, cy, w, h) plus 80 COCO class scores per
candidate (N = 2184, 5040 and 8400 for the three sizes). behind-you only uses class 0 (person).

YOLOv8 and its weights are © Ultralytics, licensed under AGPL-3.0.
