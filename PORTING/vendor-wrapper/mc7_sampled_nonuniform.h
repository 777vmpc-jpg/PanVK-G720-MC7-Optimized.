/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum mc7_nu_opcode {
    MC7_NU_EXTENSION = 10, MC7_NU_ENTRY_POINT = 15, MC7_NU_CAPABILITY = 17,
    MC7_NU_TYPE_IMAGE = 25, MC7_NU_TYPE_SAMPLER = 26, MC7_NU_TYPE_SAMPLED_IMAGE = 27,
    MC7_NU_TYPE_ARRAY = 28, MC7_NU_TYPE_RUNTIME_ARRAY = 29, MC7_NU_TYPE_POINTER = 32,
    MC7_NU_CONSTANT = 43, MC7_NU_CONSTANT_NULL = 46, MC7_NU_SPEC_CONSTANT = 50,
    MC7_NU_VARIABLE = 59, MC7_NU_LOAD = 61, MC7_NU_ACCESS_CHAIN = 65,
    MC7_NU_IN_BOUNDS_ACCESS_CHAIN = 66, MC7_NU_DECORATE = 71, MC7_NU_COPY_OBJECT = 83,
    MC7_NU_SAMPLED_IMAGE = 86, MC7_NU_IMAGE = 100,
};
enum {
    MC7_NU_DECORATION = 5300, MC7_NU_SHADER_CAP = 5301, MC7_NU_SAMPLED_CAP = 5307,
    MC7_NU_UNIFORM_CONSTANT = 0, MC7_NU_FRAGMENT = 4,
};
enum mc7_nu_kind {
    MC7_NU_OTHER, MC7_NU_SAMPLE_TYPE, MC7_NU_DESCRIPTOR_ARRAY, MC7_NU_ARRAY_POINTER,
    MC7_NU_DESCRIPTOR_TABLE, MC7_NU_UNIFORM_INDEX, MC7_NU_DIVERGENT,
};
struct mc7_nu_id {
    enum mc7_nu_kind kind;
    bool decorated;
};

/* The host compiler marks divergent descriptors in its library. Apply the
 * same rule to direct sampled-image array accesses in the final fragment
 * module after runtime rewrites. The caller validates the changed module. */
static uint32_t *mc7_sampled_nonuniform(const uint32_t *words, size_t count,
                                       size_t *out_count, unsigned *out_marks)
{
    *out_count = 0;
    *out_marks = 0;
    if (count < 5 || count > 65536 || words[0] != 0x07230203u ||
        !words[3] || words[3] > 65536)
        return NULL;

    static const char extension[] = "SPV_EXT_descriptor_indexing";
    enum { extension_words = (sizeof(extension) + 3) / 4 };
    unsigned bound = words[3];
    struct mc7_nu_id *ids = calloc(bound, sizeof(*ids));
    if (!ids)
        return NULL;

    size_t caps_end = 5, decl_start = count;
    bool shader_cap = false, sampled_cap = false, has_extension = false;
    unsigned entries = 0;
    uint32_t *out = NULL;
    for (size_t i = 5; i < count;) {
        const uint32_t *op = words + i;
        unsigned len = op[0] >> 16, code = op[0] & 0xffffu;
        if (!len || len > count - i)
            goto done;
        if (decl_start == count && code >= 19 && code <= 39)
            decl_start = i;

        switch (code) {
        case MC7_NU_CAPABILITY:
            if (len != 2)
                goto done;
            caps_end = i + len;
            shader_cap |= op[1] == MC7_NU_SHADER_CAP;
            sampled_cap |= op[1] == MC7_NU_SAMPLED_CAP;
            break;
        case MC7_NU_EXTENSION:
            has_extension |= len == 1 + extension_words &&
                !memcmp(op + 1, extension, sizeof(extension));
            break;
        case MC7_NU_ENTRY_POINT:
            if (len < 4 || op[1] != MC7_NU_FRAGMENT || ++entries != 1)
                goto done;
            break;
        case MC7_NU_DECORATE:
            if (len == 3 && op[1] < bound && op[2] == MC7_NU_DECORATION)
                ids[op[1]].decorated = true;
            break;
        case MC7_NU_TYPE_IMAGE:
            /* Dim 0 through 4 are sampled images that use this feature.
             * Texel buffers and input attachments have separate features. */
            if (len >= 9 && op[1] < bound && op[3] <= 4 && op[7] == 1)
                ids[op[1]].kind = MC7_NU_SAMPLE_TYPE;
            break;
        case MC7_NU_TYPE_SAMPLER:
            if (len == 2 && op[1] < bound)
                ids[op[1]].kind = MC7_NU_SAMPLE_TYPE;
            break;
        case MC7_NU_TYPE_SAMPLED_IMAGE:
        case MC7_NU_TYPE_ARRAY:
        case MC7_NU_TYPE_RUNTIME_ARRAY:
            if (len >= 3 && op[1] < bound && op[2] < bound &&
                ids[op[2]].kind == MC7_NU_SAMPLE_TYPE)
                ids[op[1]].kind = code == MC7_NU_TYPE_SAMPLED_IMAGE ?
                    MC7_NU_SAMPLE_TYPE : MC7_NU_DESCRIPTOR_ARRAY;
            break;
        case MC7_NU_TYPE_POINTER:
            if (len == 4 && op[1] < bound && op[2] == MC7_NU_UNIFORM_CONSTANT &&
                op[3] < bound && ids[op[3]].kind == MC7_NU_DESCRIPTOR_ARRAY)
                ids[op[1]].kind = MC7_NU_ARRAY_POINTER;
            break;
        case MC7_NU_VARIABLE:
            if (len >= 4 && op[1] < bound && op[2] < bound && op[3] == MC7_NU_UNIFORM_CONSTANT &&
                ids[op[1]].kind == MC7_NU_ARRAY_POINTER)
                ids[op[2]].kind = MC7_NU_DESCRIPTOR_TABLE;
            break;
        case MC7_NU_CONSTANT:
        case MC7_NU_CONSTANT_NULL:
        case MC7_NU_SPEC_CONSTANT:
            if (len >= 3 && op[2] < bound)
                ids[op[2]].kind = MC7_NU_UNIFORM_INDEX;
            break;
        case MC7_NU_ACCESS_CHAIN:
        case MC7_NU_IN_BOUNDS_ACCESS_CHAIN:
            if (len == 5 && op[2] < bound && op[3] < bound && op[4] < bound &&
                ids[op[3]].kind == MC7_NU_DESCRIPTOR_TABLE &&
                ids[op[4]].kind != MC7_NU_UNIFORM_INDEX)
                ids[op[2]].kind = MC7_NU_DIVERGENT;
            break;
        case MC7_NU_LOAD:
        case MC7_NU_COPY_OBJECT:
        case MC7_NU_IMAGE:
        case MC7_NU_SAMPLED_IMAGE:
            if (len >= 4 && op[2] < bound &&
                ((op[3] < bound && ids[op[3]].kind == MC7_NU_DIVERGENT) ||
                 (code == MC7_NU_SAMPLED_IMAGE && len == 5 && op[4] < bound &&
                  ids[op[4]].kind == MC7_NU_DIVERGENT)))
                ids[op[2]].kind = MC7_NU_DIVERGENT;
            break;
        }
        i += len;
    }

    unsigned marks = 0;
    for (unsigned id = 1; id < bound; id++)
        marks += ids[id].kind == MC7_NU_DIVERGENT && !ids[id].decorated;
    if (!marks || !entries || caps_end > decl_start || decl_start == count)
        goto done;
    bool add_extension = words[1] < 0x00010500 && !has_extension;
    size_t n = count + 3u * marks + 2u * (!shader_cap + !sampled_cap) +
        (add_extension ? 1u + extension_words : 0u);
    out = malloc(n * sizeof(*out));
    if (!out)
        goto done;
    memcpy(out, words, caps_end * sizeof(*out));
    size_t at = caps_end;
    if (!shader_cap) {
        out[at++] = 2u << 16 | MC7_NU_CAPABILITY;
        out[at++] = MC7_NU_SHADER_CAP;
    }
    if (!sampled_cap) {
        out[at++] = 2u << 16 | MC7_NU_CAPABILITY;
        out[at++] = MC7_NU_SAMPLED_CAP;
    }
    if (add_extension) {
        out[at++] = (1u + extension_words) << 16 | MC7_NU_EXTENSION;
        memset(out + at, 0, extension_words * sizeof(*out));
        memcpy(out + at, extension, sizeof(extension));
        at += extension_words;
    }
    memcpy(out + at, words + caps_end, (decl_start - caps_end) * sizeof(*out));
    at += decl_start - caps_end;
    for (unsigned id = 1; id < bound; id++) {
        if (ids[id].kind != MC7_NU_DIVERGENT || ids[id].decorated)
            continue;
        out[at++] = 3u << 16 | MC7_NU_DECORATE;
        out[at++] = id;
        out[at++] = MC7_NU_DECORATION;
    }
    memcpy(out + at, words + decl_start, (count - decl_start) * sizeof(*out));
    *out_count = n;
    *out_marks = marks;
done:
    free(ids);
    return out;
}
