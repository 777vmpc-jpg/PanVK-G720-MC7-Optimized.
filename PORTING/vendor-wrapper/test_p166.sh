#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# P166 (118.40.225) from the root of the workspace: test_p166.sh <new directory> <directories to include...>
set -euxo pipefail
p=PORTING/vendor-wrapper; d=$1; shift; mkdir -p $d
glslangValidator -V -DCROWD $p/test_p166.vert -o $d/0.spv; glslangValidator -V $p/test_p166.vert -o $d/1.spv
glslangValidator -V $p/test_p166.frag -o $d/2.spv; glslangValidator -V -DBIG $p/test_p166.frag -o $d/3.spv; glslangValidator -V -DBIG -DDROPS $p/test_p166.frag -o $d/4.spv
cc -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-missing-field-initializers -Wno-misleading-indentation -fsanitize=address,undefined "$@" -I$p $p/test_p166_scene.c -o $d/test
$d/test $d/{0,1,2,3,4}.spv
