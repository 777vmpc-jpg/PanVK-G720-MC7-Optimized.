package mc7.fc27;

import java.io.*;
import java.nio.*;
import java.nio.file.*;
import java.security.MessageDigest;
import java.util.Arrays;

public final class ZbicStreamTest {
    private static byte[] nso(byte[] packed, byte[] plain) throws Exception {
        var out = ByteBuffer.allocate(256 + packed.length + 4 + 7).order(ByteOrder.LITTLE_ENDIAN);
        out.putInt(0, 0x304f534e);
        // text ZBIC with SHA; rodata and data raw. Include uninitialized BSS after data.
        out.putInt(12, 0x80 | 1 | 8 | 16);
        out.putInt(0x10, 256);
        out.putInt(0x18, plain.length);
        out.putInt(0x60, packed.length);
        out.putInt(0x20, 256 + packed.length);
        out.putInt(0x24, plain.length);
        out.putInt(0x28, 4);
        out.putInt(0x30, 260 + packed.length);
        out.putInt(0x34, plain.length + 4);
        out.putInt(0x38, 7);
        out.putInt(0x3c, 1337);
        out.position(0xa0);
        out.put(MessageDigest.getInstance("SHA-256").digest(plain));
        out.put(MessageDigest.getInstance("SHA-256").digest(new byte[4]));
        out.position(256);
        out.put(packed);
        return out.array();
    }

    private static String verify(byte[] image) throws Exception {
        return NsoInspector.verify(new ByteArrayInputStream(image), image.length, ZbicStream::decode);
    }

    private static void rejects(byte[] image, String expected) throws Exception {
        try { verify(image); throw new AssertionError("input should fail"); }
        catch (IOException e) {
            if (!e.getMessage().contains(expected)) throw new AssertionError(e);
        }
    }

    public static void main(String[] args) throws Exception {
        byte[] packed = Files.readAllBytes(Path.of(args[0]));
        if (packed.length < 65536) throw new AssertionError("fixture must cross input buffers");
        byte[] plain = new byte[524288];
        int seed = 421;
        for (int i = 0; i < plain.length; ++i) {
            seed = seed * 1664525 + 1013904223;
            plain[i] = (byte) (i % 128 < 80 ? i % 11 : seed >>> 24);
        }
        var out = new ByteArrayOutputStream();
        ZbicStream.decode(new ByteArrayInputStream(packed), packed.length, plain.length, out);
        if (!Arrays.equals(plain, out.toByteArray())) throw new AssertionError("wrong bytes");
        byte[] image = nso(packed, plain);
        String report = verify(image);
        if (!report.contains(".text: 524288 bytes (ZBIC), SHA-256 confere")
                || !report.contains(".rodata: 4 bytes (RAW), SHA-256 confere")
                || !report.contains(".data: 7 bytes (RAW), sem hash")) throw new AssertionError(report);
        byte[] bad = image.clone();
        bad[0xa0] ^= 1;
        rejects(bad, "SHA-256");
        bad = image.clone();
        bad[256] ^= 1;
        rejects(bad, "Assinatura ZBIC");
        bad = image.clone();
        ByteBuffer.wrap(bad).order(ByteOrder.LITTLE_ENDIAN).putInt(0x34, 4);
        rejects(bad, "Overlapping NSO virtual");
        bad = image.clone();
        ByteBuffer.wrap(bad).order(ByteOrder.LITTLE_ENDIAN).putInt(0x60, packed.length - 1);
        rejects(bad, "ZBIC");
        bad = image.clone();
        ByteBuffer.wrap(bad).order(ByteOrder.LITTLE_ENDIAN).putInt(0x28, 5);
        rejects(bad, "Overlapping NSO virtual");
        System.out.println("ZBIC JNI, complete NSO hashing, and refusal of invalid input: OK");
    }
}
