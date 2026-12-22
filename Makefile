
TARGET = Numanizer
DEBUG = 0
OPT = -O3

CPP_SOURCES = src/main.cpp \
              src/numanizer.cpp \
              src/pitch_tracker.cpp \
              src/slayer.cpp

LIBDAISY_DIR ?= ../libDaisy
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile
