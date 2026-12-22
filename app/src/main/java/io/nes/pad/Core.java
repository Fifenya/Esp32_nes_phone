package io.nes.pad;

final class Core {
    static { System.loadLibrary("nes"); }
    static native String load(byte[] rom);
    static native void frame(int pad, int[] pixels, short[] audio, int samples);
    static native void reset();
    static native byte[] takeSave();
    static native void restoreSave(byte[] data);
}
