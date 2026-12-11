package mc7.fc27;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.channels.FileChannel;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.util.Arrays;

public final class NupProbeTest {
    private static final long BASE = 0x0100C49025D3E000L;
    private static final int TOC_OFFSET = 128;
    private static final int TOC_SIZE = 48 + 64 + 24;

    private static byte[] fixture(long titleId, int kind, int version, int flags, int root) throws Exception {
        int end = (TOC_OFFSET + TOC_SIZE + 15) & ~15;
        ByteBuffer file = ByteBuffer.allocate(end).order(ByteOrder.LITTLE_ENDIAN);
        file.position(TOC_OFFSET);
        file.putInt(0x01434F54).putInt(1).putLong(1).putLong(0).putLong(TOC_SIZE).putLong(0).putLong(0);
        file.putLong(titleId).putInt(root).putInt(-1).putInt(0).putInt(version).put((byte) kind).put((byte) flags);
        byte[] hash = MessageDigest.getInstance("SHA-256")
            .digest(Arrays.copyOfRange(file.array(), TOC_OFFSET, TOC_OFFSET + TOC_SIZE));
        file.position(0);
        file.putInt(0x0150554E).putShort((short) TOC_OFFSET).putShort((short) 1);
        file.putLong(TOC_OFFSET).putLong(TOC_SIZE).put(hash).putLong(end).putLong(end).putInt(1);
        return file.array();
    }

    private static void check(boolean ok, String what) {
        if (!ok) throw new AssertionError(what);
    }

    private static NupProbe.Entry probe(byte[] file) throws IOException {
        Path test = Files.createTempFile("nup-probe-test", ".nup");
        try {
            Files.write(test, file);
            try (FileChannel fd = FileChannel.open(test)) {
                fd.position(17);
                var entries = NupProbe.inspect(fd);
                check(fd.position() == 17, "file position was modified");
                check(entries.size() == 1, "fixture must report one package");
                return entries.get(0);
            }
        } finally {
            Files.delete(test);
        }
    }

    private static void rejected(byte[] file, String why) throws Exception {
        try { probe(file); }
        catch (IOException e) {
            check(e.getMessage().contains(why), "unexpected error: " + e.getMessage());
            return;
        }
        throw new AssertionError("unexpected acceptance: " + why);
    }

    public static void main(String[] args) throws Exception {
        byte[] base = fixture(BASE, 0, 0, 0, 0);
        NupProbe.Entry b = probe(base);
        check(b.matchesFc27() && b.hasRomFs() && !b.hasExeFs(), "title metadata");
        NupProbe.Entry update = probe(fixture(BASE | 0x800L, 1, 655360, 1, 0));
        check(update.matchesFc27() && update.version() == 655360 && update.standaloneUpdate(), "update metadata");
        check(!probe(fixture(0x0100000000001000L, 0, 0, 0, 0)).matchesFc27(), "wrong title");
        byte[] corrupt = base.clone();
        corrupt[TOC_OFFSET + 8] ^= 1;
        rejected(corrupt, "SHA-256");
        rejected(Arrays.copyOf(base, base.length - 1), "size mismatch");
        rejected(fixture(BASE, 0, 0, 0, 1), "missing directory");
        rejected(fixture(BASE, 8, 0, 0, 0), "kind or flags");
        rejected(new byte[80], "Missing complete");
        ByteBuffer.wrap(base).order(ByteOrder.LITTLE_ENDIAN).putLong(0x10, Long.MAX_VALUE);
        rejected(base, "Index outside");
        System.out.println("PASS: NUP package probe (9 synthetic cases)");
    }
}
