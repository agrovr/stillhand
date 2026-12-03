#!/bin/bash
# Builds and boots Stillhand. Then open http://localhost:8080   Stop with Ctrl+C.
set -e
cd "$(dirname "$0")"
./build.sh
echo "Starting QNX. When you see CHAIR_READY, open http://localhost:8080"
./run-image.sh image/chair.build "${1:-86400}"
