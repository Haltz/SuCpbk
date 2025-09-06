#!/bin/bash

# make clean
# make -j64

# GDB="gdb --args"

$GDB ./MQSim -i ./evaluation/dev/ssdconfig.xml -w ./evaluation/dev/workload.xml
# Merge read transactions into one.

# valgrind --tool=memcheck --show-leak-kinds=all --error-limit=no --track-origins=yes --leak-check=no --verbose --log-file=valgrind-out.txt --suppressions=valgrind-suppressions.txt ./MQSim -i ./evaluation/dev/ssdconfig.xml -w ./evaluation/dev/workload.xml