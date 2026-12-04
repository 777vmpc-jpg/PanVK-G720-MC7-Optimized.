/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>

#include "mc7_sampled_nonuniform.h"

int main(int argc, char **argv)
{
    assert(argc == 3);
    uint32_t input[1024];
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    size_t count = fread(input, sizeof(*input), 1024, file);
    assert(count < 1024 && feof(file));
    fclose(file);

    size_t output_count;
    unsigned marks;
    uint32_t *output = mc7_sampled_nonuniform(input, count, &output_count, &marks);
    assert(output && marks == 2);
    size_t same_count;
    unsigned same_marks;
    assert(!mc7_sampled_nonuniform(output, output_count, &same_count, &same_marks));
    assert(!same_count && !same_marks);

    file = fopen(argv[2], "wb");
    assert(file);
    assert(fwrite(output, sizeof(*output), output_count, file) == output_count);
    assert(!fclose(file));
    free(output);
    return 0;
}
