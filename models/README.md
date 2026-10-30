# Models

Model weights are not committed. Export them once with Python; the app itself is pure C++.

## yolov8n (ONNX)

```sh
conda create -n behind-you-export python=3.11 -y
conda activate behind-you-export
pip install ultralytics
yolo export model=yolov8n.pt format=onnx imgsz=640 opset=12
```

Move the resulting `yolov8n.onnx` into this folder.

The output tensor is `[1, 84, 8400]`: 4 box values (cx, cy, w, h) plus 80 COCO class scores per candidate. behind-you only uses class 0 (person).

YOLOv8 and its weights are © Ultralytics, licensed under AGPL-3.0.
