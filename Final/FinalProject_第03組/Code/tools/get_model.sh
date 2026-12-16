#!/bin/bash
# 下載 YOLOv3-tiny 模型（cfg + weights，約 34 MB）到 app/models/
# 在 TX2 上執行：bash tools/get_model.sh
set -e
cd "$(dirname "$0")/../app"
mkdir -p models
wget -O models/yolov3-tiny.cfg https://raw.githubusercontent.com/pjreddie/darknet/master/cfg/yolov3-tiny.cfg
wget -O models/yolov3-tiny.weights https://pjreddie.com/media/files/yolov3-tiny.weights
ls -lh models
