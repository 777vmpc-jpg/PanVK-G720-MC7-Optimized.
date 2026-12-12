package mc7.fc27;

import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.channels.FileChannel;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.util.Arrays;

public final class NsoInspectorTest {
    private static byte[] nso(int flags, byte[] body, int decoded) {
        ByteBuffer b = ByteBuffer.allocate(256 + body.length).order(ByteOrder.LITTLE_ENDIAN);
        b.putInt(0, 0x304F534E).putInt(12, flags).putInt(16, 256)
            .putInt(24, decoded).putInt(0x60, body.length);
        b.put(0x40, (byte) 0x73).put(0x41, (byte) 0x1a);
        b.position(256); b.put(body);
        return b.array();
    }

    private static byte[] nup(byte[] payload, boolean badExtent) throws Exception {
        final int start = 128, indexSize = 48 + 64 + 48 + 80 + 4 + 4;
        int blob = (start + indexSize + 15) & ~15;
        ByteBuffer b = ByteBuffer.allocate(blob + payload.length).order(ByteOrder.LITTLE_ENDIAN);
        b.position(start);
        b.putInt(0x01434F54).putInt(1).putLong(2).putLong(1).putLong(indexSize - 4L).putLong(4).putLong(0);
        int p = b.position();
        b.putLong(0x0100C49025D3E800L).putInt(0).putInt(1).putInt(0).putInt(655360).put((byte) 1).put((byte) 1);
        b.position(p + 64 + 24); // second directory: one child, file index 0.
        b.putInt(0).putInt(0).putInt(0).putInt(1).putLong(0);
        p = b.position();
        b.putInt(0).putInt(4).putLong(payload.length).putLong(badExtent ? blob + 16 : blob).putLong(payload.length);
        b.position(p + 80);
        b.putInt(2).put(new byte[] {'m', 'a', 'i', 'n'});
        b.position(blob);
        b.put(payload);
        byte[] hash = MessageDigest.getInstance("SHA-256")
            .digest(Arrays.copyOfRange(b.array(), start, start + indexSize));
        b.position(0);
        b.putInt(0x0150554E).putShort((short) start).putShort((short) 1).putLong(start).putLong(indexSize)
            .put(hash).putLong(blob).putLong(b.array().length).putInt(1);
        return b.array();
    }

    private static void check(boolean ok, String failure) {
        if (!ok) throw new AssertionError(failure);
    }

    private static NsoInspector.Report file(byte[] bytes) throws IOException {
        Path tmp = Files.createTempFile("nup-main-test", ".nup");
        try {
            Files.write(tmp, bytes);
            try (FileChannel ch = FileChannel.open(tmp)) {
                var match = NupProbe.findFc27Main(ch);
                check(match != null && match.version() == 655360 && match.main().codec() == 0, "selected main");
                try (var in = new ExtentInput(ch, match.main())) {
                    return NsoInspector.inspect(in, match.main().decodedBytes());
                }
            }
        } finally { Files.delete(tmp); }
    }

    private static NsoInspector.Report direct(byte[] bytes) throws IOException {
        return NsoInspector.inspect(new ByteArrayInputStream(bytes), bytes.length);
    }

    private static void rejected(byte[] bytes, boolean inNup) throws Exception {
        try { if (inNup) file(bytes); else direct(bytes); }
        catch (IOException expected) { return; }
        throw new AssertionError("accepted malformed input");
    }

    public static void main(String[] args) throws Exception {
        byte[] raw = nso(0, new byte[64], 64);
        var r = file(nup(raw, false));
        check(r.previewBytes() == 64 && r.buildId().startsWith("731a") && r.text().size() == 64, "NSO RAW");
        byte[] lz4 = new byte[] {0x1f, 7, 1, 0, 39, 0x50, 8, 8, 8, 8, 8};
        var l = direct(nso(1, lz4, 64));
        check(l.previewBytes() == 64 && l.text().compression().equals("LZ4"), "LZ4 prefix");
        var z = direct(nso(129, new byte[] {1}, 64));
        check(z.previewBytes() == 0 && z.text().compression().equals("ZBIC"), "ZBIC recognized before decode");
        rejected(nup(raw, true), true);
        rejected(nso(1, new byte[] {0x10, 1, 0, 0}, 64), false);
        rejected(Arrays.copyOf(raw, 257), false);
        System.out.println("PASS: .nup ExeFS/main selection, RAW and LZ4 preview, ZBIC and malformed bounds");
    }
}
