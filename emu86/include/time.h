// For EMU_CLOCK_TYPE in src/utils.h
#pragma once
#define CLOCK_MONOTONIC 1
struct timespec
{
    long tv_sec, tv_nsec;
};
