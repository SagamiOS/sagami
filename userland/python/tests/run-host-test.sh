#!/bin/sh
# Build and run the Python subset interpreter host test.
set -eu
cd "$(dirname "$0")"
cc -std=c11 -Wall -Wextra -Werror -O2 -o /tmp/sagami-python-host-test host_test.c
/tmp/sagami-python-host-test
