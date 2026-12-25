#!/bin/sh
export LD_LIBRARY_PATH=../../../ui/src:../../../engine/src:$LD_LIBRARY_PATH
export DYLD_FALLBACK_LIBRARY_PATH=../../../ui/src:../../../engine/src:$DYLD_FALLBACK_LIBRARY_PATH
exec ./vrlifecycle_test "$@"
