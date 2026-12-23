#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
insmod ko/nv_dma_copy.ko
rmmod nv_dma_copy
