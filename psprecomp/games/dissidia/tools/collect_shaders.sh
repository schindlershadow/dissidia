#!/bin/bash
# collect_shaders.sh: merge the shader sources every test device recorded into android/shaders/ (the shipped shader pack list).
# The devices and options are in android/sync_shader_list.py, which the Android build also runs.
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
exec python3 -I "$ROOT/android/sync_shader_list.py" "$@"
