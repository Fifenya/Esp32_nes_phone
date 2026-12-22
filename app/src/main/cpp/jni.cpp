#include <jni.h>
#include <vector>
#include "nes_core.h"

static Nes nes;
static std::vector<uint8_t> prg, chr;
static uint8_t fb[256 * 240];

#define JNI(ret, name) extern "C" JNIEXPORT ret JNICALL Java_io_nes_pad_Core_##name

// null = успех, иначе текст ошибки; при ошибке прежняя игра остаётся
JNI(jstring, load)(JNIEnv* env, jclass, jbyteArray data) {
  const size_t len = env->GetArrayLength(data);
  std::vector<uint8_t> d(len);
  env->GetByteArrayRegion(data, 0, len, (jbyte*)d.data());
  NesRom r; char msg[96];
  if (len < 16) return env->NewStringUTF("File too small");
  if (!nesParseHeader(d.data(), r, msg, sizeof(msg))) return env->NewStringUTF(msg);
  const size_t off = 16 + (r.trainer ? 512 : 0);
  if (off + (size_t)r.prgBytes + r.chrBytes > len) return env->NewStringUTF("File truncated");
  const uint8_t* p = d.data() + off;
  prg.assign(p, p + r.prgBytes);
  if (r.chrBytes) chr.assign(p + r.prgBytes, p + r.prgBytes + r.chrBytes);
  else chr.assign(8192, 0);
  nes.ppu.framebuffer = fb;
  nes.insert(r, prg.data(), chr.data());
  return nullptr;
}

JNI(void, frame)(JNIEnv* env, jclass, jint pad, jintArray pixels, jshortArray audio, jint n) {
  static uint8_t pcm8[512];
  static jshort pcm[512];
  static jint argb[256 * 240];
  if (!nes.loaded || n > 512) return;
  nes.pad = (uint8_t)pad;
  nes.runFrame(true, pcm8, n, 100, false);
  for (int i = 0; i < 256 * 240; i++) argb[i] = (jint)(0xFF000000u | NES_RGB[fb[i] & 63]);
  for (int i = 0; i < n; i++) pcm[i] = (jshort)(((int)pcm8[i] - 128) * 256);
  env->SetIntArrayRegion(pixels, 0, 256 * 240, argb);
  env->SetShortArrayRegion(audio, 0, n, pcm);
}

JNI(void, reset)(JNIEnv*, jclass) { if (nes.loaded) nes.reset(); }

// батарейная память, только если изменилась
JNI(jbyteArray, takeSave)(JNIEnv* env, jclass) {
  if (!nes.loaded || !nes.rom.battery || !nes.sramDirty) return nullptr;
  jbyteArray a = env->NewByteArray(sizeof(nes.sram));
  env->SetByteArrayRegion(a, 0, sizeof(nes.sram), (const jbyte*)nes.sram);
  nes.sramDirty = false;
  return a;
}
JNI(void, restoreSave)(JNIEnv* env, jclass, jbyteArray a) {
  if (env->GetArrayLength(a) == sizeof(nes.sram))
    env->GetByteArrayRegion(a, 0, sizeof(nes.sram), (jbyte*)nes.sram);
}
