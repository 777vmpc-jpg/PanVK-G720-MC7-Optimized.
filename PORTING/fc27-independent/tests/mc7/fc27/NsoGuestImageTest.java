package mc7.fc27;

import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.nio.file.Path;

public final class NsoGuestImageTest {
    private static NsoGuestImage load(Path dir, byte[] bytes) throws IOException {
        return NsoGuestImage.load(dir, new ByteArrayInputStream(bytes), bytes.length,
            (in, stored, decoded, out) -> { throw new AssertionError("fixture uses RAW"); });
    }

    private static byte[] fixture(long relocationType, long target, boolean needed) {
        ByteBuffer b = ByteBuffer.allocate(0x100 + 0x40 + 0x20 + 0x80).order(ByteOrder.LITTLE_ENDIAN);
        b.putInt(0, 0x304f534e);
        b.putInt(0x10, 0x100).putInt(0x14, 0).putInt(0x18, 0x40);
        b.putInt(0x20, 0x140).putInt(0x24, 0x1000).putInt(0x28, 0x20);
        b.putInt(0x30, 0x160).putInt(0x34, 0x2000).putInt(0x38, 0x80).putInt(0x3c, 0x20);
        b.putInt(0x100, 0x14000004).putInt(0x104, 0x20);
        b.putInt(0x120, 0x30444f4d).putInt(0x124, 0x2000 - 0x20);
        b.putLong(0x140, target).putLong(0x148, relocationType).putLong(0x150, 0x10);
        b.putLong(0x160, 7).putLong(0x168, 0x1000);
        b.putLong(0x170, 8).putLong(0x178, 24);
        b.putLong(0x180, 9).putLong(0x188, 24);
        if (needed) b.putLong(0x190, 1).putLong(0x198, 0);
        return b.array();
    }

    @FunctionalInterface private interface Check { void run() throws IOException; }
    private static void rejects(Check c, String reason) throws Exception {
        try { c.run(); throw new AssertionError("expected " + reason); }
        catch (IOException e) { if (!e.getMessage().contains(reason)) throw new AssertionError(e); }
    }

    public static void main(String[] args) throws Exception {
        Path dir = Files.createTempDirectory("fc27-image-");
        try {
            try (var img = load(dir, fixture(1027, 0x2080, false))) {
                var info = img.inspectModule();
                if (info.header() != 0x20 || info.dynamic() != 0x2000 || info.relativeCount() != 1
                    || info.unsupportedLinkage()) throw new AssertionError(info);
                if (img.read64(0x2080) != 0) throw new AssertionError("BSS");
                img.relocateSelf(0x7100_0000L);
                if (img.read64(0x2080) != 0x7100_0010L) throw new AssertionError("relocation");
                rejects(() -> img.relocateSelf(0x7100_0000L), "already");
                rejects(() -> img.read64(0xfff), "outside");
            }
            try (var img = load(dir, fixture(1027, 0x1000, false))) {
                rejects(() -> img.relocateSelf(0x7100_0000L), "outside writable");
            }
            try (var img = load(dir, fixture(1026, 0x2080, true))) {
                if (!img.inspectModule().unsupportedLinkage()) throw new AssertionError("external linkage");
                rejects(() -> img.relocateSelf(0x7100_0000L), "full dynamic linker");
                if (img.read64(0x2080) != 0) throw new AssertionError("partial fixup");
            }
            byte[] wrong = fixture(1027, 0x2080, false);
            wrong[0x120] = 0;
            try (var img = load(dir, wrong)) { rejects(img::inspectModule, "MOD0 not found"); }
        } finally { Files.delete(dir); }
        System.out.println("Non-executable guest image, MOD0, BSS, and self-contained RELA: OK");
    }
}
