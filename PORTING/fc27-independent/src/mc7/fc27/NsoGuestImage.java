package mc7.fc27;

import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.channels.FileChannel;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

/** A sparse, non-executable guest image. Host addresses never enter relocation records. */
public final class NsoGuestImage implements AutoCloseable {
    private static final long ARM64_RELATIVE = 1027;
    private static final int MOD0 = 0x30444f4d;
    private static final long MAX_RELOCS = 1_000_000;
    private final Path file;
    private final FileChannel disk;
    private NsoInspector.Segment[] ranges;
    private long bss;
    private boolean sealed;
    private boolean relocated;

    private NsoGuestImage(Path file, FileChannel disk) { this.file = file; this.disk = disk; }

    public static NsoGuestImage load(Path cache, InputStream input, long length,
                                    NsoInspector.ZbicDecoder zbic) throws IOException {
        Path file = Files.createTempFile(cache, "fc27-nso-", ".guest");
        NsoGuestImage image;
        try {
            image = new NsoGuestImage(file, FileChannel.open(file,
                StandardOpenOption.READ, StandardOpenOption.WRITE, StandardOpenOption.DELETE_ON_CLOSE));
        } catch (IOException e) {
            Files.deleteIfExists(file);
            throw e;
        }
        try {
            NsoInspector.decode(input, length, zbic, image);
            return image;
        } catch (IOException | RuntimeException | Error e) {
            try { image.close(); } catch (IOException cleanup) { e.addSuppressed(cleanup); }
            throw e;
        }
    }

    void begin(NsoInspector.Segment[] bounds, long bssSize) {
        ranges = bounds.clone();
        bss = bssSize;
    }

    void append(long offset, byte[] bytes, int start, int count) throws IOException {
        require(!sealed, "Guest image is sealed");
        write(offset, ByteBuffer.wrap(bytes, start, count));
    }

    void seal() throws IOException {
        long end = 0;
        for (int i = 0; i < ranges.length; ++i)
            end = Math.max(end, ranges[i].memoryOffset() + ranges[i].size() + (i == 2 ? bss : 0));
        if (disk.size() < end) write(end - 1, ByteBuffer.wrap(new byte[1]));
        sealed = true;
    }

    public record ModuleInfo(long entry, long header, long dynamic, long relativeCount, boolean unsupportedLinkage) {}
    private record Fixup(long target, long value) {}
    private record Analysis(ModuleInfo info, List<Fixup> fixups) {}

    public ModuleInfo inspectModule() throws IOException { return analyze(0, false).info(); }

    /** Only self-contained R_AARCH64_RELATIVE images. No JNI execution or service stubs. */
    public synchronized ModuleInfo relocateSelf(long guestBase) throws IOException {
        require(guestBase >= 0 && (guestBase & 4095) == 0 && guestBase <= Long.MAX_VALUE - (1L << 32),
                "Invalid guest load base");
        require(!relocated, "Image already relocated");
        Analysis plan = analyze(guestBase, true);
        require(!plan.info().unsupportedLinkage(), "Image needs a full dynamic linker");
        for (Fixup fix : plan.fixups()) {
            ByteBuffer b = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN);
            b.putLong(fix.value());
            b.flip();
            write(fix.target(), b);
        }
        relocated = true;
        return plan.info();
    }

    private Analysis analyze(long base, boolean makeFixups) throws IOException {
        require(sealed, "Guest image not verified");
        long entry = ranges[0].memoryOffset();
        long mod = entry + Integer.toUnsignedLong(read(entry, 8).getInt(4));
        require((mod & 3) == 0, "Unaligned MOD0 header");
        ByteBuffer header = read(mod, 28);
        require(header.getInt(0) == MOD0, "MOD0 not found");
        long dyn = mod + header.getInt(4);
        require((dyn & 7) == 0, "Unaligned dynamic table");
        Map<Long, Long> tags = new HashMap<>();
        boolean unsupported = false, terminated = false;
        for (int i = 0; i < 1024; ++i) {
            ByteBuffer item = read(dyn + i * 16L, 16);
            long tag = item.getLong(), value = item.getLong();
            if (tag == 0) { terminated = true; break; }
            if (tag == 7 || tag == 8 || tag == 9) {
                require(tags.putIfAbsent(tag, value) == null, "Duplicate relocation tag");
            } else if (tag == 1 || tag == 2 || tag == 17 || tag == 18 || tag == 22
                       || tag == 23 || tag == 35 || tag == 36 || tag == 37) {
                unsupported = true;  // NEEDED, PLT, REL, TEXTREL, RELR.
            }
        }
        require(terminated, "Unterminated dynamic table");
        long size = tags.getOrDefault(8L, 0L), pointer = tags.getOrDefault(7L, 0L);
        require(size >= 0 && size % 24 == 0 && size / 24 <= MAX_RELOCS
                && tags.getOrDefault(9L, 24L) == 24, "Invalid RELA sizes");
        if (size != 0) require(tags.containsKey(7L) && (pointer & 7) == 0 && contains(pointer, size, false, false),
                               "RELA table outside image");
        List<Fixup> fixups = new ArrayList<>();
        Set<Long> written = makeFixups ? new HashSet<>() : Set.of();
        long count = 0;
        for (long i = 0; i < size; i += 24) {
            ByteBuffer item = read(pointer + i, 24);
            long target = item.getLong(), kind = item.getLong(), addend = item.getLong();
            if (kind == 0) continue;
            if (kind != ARM64_RELATIVE) { unsupported = true; continue; }
            require((target & 7) == 0 && contains(target, 8, true, true),
                    "Relative relocation target outside writable guest data");
            require(contains(addend, 1, false, true), "Relative relocation value outside guest image");
            ++count;
            if (makeFixups) {
                require(written.add(target), "Duplicate relative relocation target");
                fixups.add(new Fixup(target, base + addend));
            }
        }
        return new Analysis(new ModuleInfo(entry, mod, dyn, count, unsupported), fixups);
    }

    private boolean contains(long start, long count, boolean dataOnly, boolean withBss) {
        if (start < 0 || count <= 0) return false;
        for (int i = dataOnly ? 2 : 0; i < ranges.length; ++i) {
            long offset = ranges[i].memoryOffset();
            long n = ranges[i].size() + (i == 2 && withBss ? bss : 0);
            if (start >= offset && start - offset <= n && count <= n - (start - offset)) return true;
        }
        return false;
    }

    public long read64(long address) throws IOException {
        require(sealed && contains(address, 8, false, true), "Guest read outside segments");
        return readFile(address, 8).getLong();
    }

    private ByteBuffer read(long address, int n) throws IOException {
        require(contains(address, n, false, false), "Module metadata outside file-backed segments");
        return readFile(address, n);
    }

    private ByteBuffer readFile(long address, int n) throws IOException {
        ByteBuffer b = ByteBuffer.allocate(n).order(ByteOrder.LITTLE_ENDIAN);
        while (b.hasRemaining()) {
            int got = disk.read(b, address + b.position());
            if (got <= 0) throw new EOFException("Truncated guest image");
        }
        b.flip();
        return b;
    }

    private void write(long address, ByteBuffer b) throws IOException {
        while (b.hasRemaining()) {
            int n = disk.write(b, address);
            if (n <= 0) throw new IOException("Partial guest image write");
            address += n;
        }
    }

    @Override public void close() throws IOException {
        try { disk.close(); } finally { Files.deleteIfExists(file); }
    }

    private static void require(boolean check, String reason) throws IOException {
        if (!check) throw new IOException(reason);
    }
}
