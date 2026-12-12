#include <jni.h>
#include <cstdint>
#include "zstd.h"

namespace {
jlong fail(JNIEnv* env, const char* why) {
    if (auto cls = env->FindClass("java/io/IOException")) env->ThrowNew(cls, why);
    return 0;
}
ZSTD_DCtx* ptr(jlong p) { return reinterpret_cast<ZSTD_DCtx*>(static_cast<intptr_t>(p)); }
}
extern "C" JNIEXPORT jlong JNICALL Java_mc7_fc27_ZbicStream_create(JNIEnv* env, jclass) {
    auto* ctx = ZSTD_createDCtx();
    if (!ctx) return fail(env, "Sem memória para ZBIC");
    const auto r = ZSTD_DCtx_setParameter(ctx, ZSTD_d_windowLogMax, 28);
    if (ZSTD_isError(r)) {
        ZSTD_freeDCtx(ctx);
        return fail(env, ZSTD_getErrorName(r));
    }
    return static_cast<jlong>(reinterpret_cast<intptr_t>(ctx));
}
extern "C" JNIEXPORT void JNICALL Java_mc7_fc27_ZbicStream_close(JNIEnv*, jclass, jlong p) {
    ZSTD_freeDCtx(ptr(p));
}
extern "C" JNIEXPORT jlong JNICALL Java_mc7_fc27_ZbicStream_step(
    JNIEnv* env, jclass, jlong p, jbyteArray src, jint off, jint len, jbyteArray dst) {
    if (!p || off < 0 || len < 0 || off > env->GetArrayLength(src) || len > env->GetArrayLength(src) - off)
        return fail(env, "Limite de entrada ZBIC inválido");
    const auto capacity = env->GetArrayLength(dst);
    auto* in = env->GetByteArrayElements(src, nullptr);
    if (!in) return 0;
    auto* out = env->GetByteArrayElements(dst, nullptr);
    if (!out) {
        env->ReleaseByteArrayElements(src, in, JNI_ABORT);
        return 0;
    }
    ZSTD_inBuffer from{in + off, static_cast<size_t>(len), 0};
    ZSTD_outBuffer to{out, static_cast<size_t>(capacity), 0};
    const auto r = ZSTD_decompressStream(ptr(p), &to, &from);
    env->ReleaseByteArrayElements(src, in, JNI_ABORT);
    env->ReleaseByteArrayElements(dst, out, ZSTD_isError(r) ? JNI_ABORT : 0);
    if (ZSTD_isError(r)) return fail(env, ZSTD_getErrorName(r));
    return static_cast<jlong>((uint64_t{from.pos} << 32) | (uint64_t{to.pos} << 1) | (r == 0));
}
