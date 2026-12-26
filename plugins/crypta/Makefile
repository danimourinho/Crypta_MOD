#!/usr/bin/make -f
# DSP-only LV2 build. NAME = the bundle name; the binary is <NAME>_dsp.so.
NAME = crypta
FILES_DSP = CryptaPlugin.cpp Crypta.cpp Cabinet.cpp CircuitDrive.cpp ClassicDrive.cpp Dynamics.cpp ImpulseFile.cpp Shapers.cpp
include ../../dpf/Makefile.plugins.mk

# The MOD builder compiles with -O2, where GCC leaves the oversampling filters unvectorised.
BUILD_CXX_FLAGS += -O3

TARGETS = lv2_dsp
all: $(TARGETS)
