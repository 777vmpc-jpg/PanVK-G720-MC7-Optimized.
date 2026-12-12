package mc7.fc27;

import java.io.EOFException;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.channels.FileChannel;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.ArrayList;
import java.util.List;

/** Read-only NUP v1 package probe, implemented from a55uka/nup SPEC.md (92089de3).
 * It verifies the index hash and resolves metadata and the ExeFS main extent without extracting files.
 * A valid hash checks integrity, not authenticity. Never treat it as authority to execute code. */
public final class NupProbe {
    private static final int HEADER_BYTES = 128;
    private static final int TOC_HEADER_BYTES = 48;
    private static final int PACKAGE_BYTES = 64;
    private static final int DIR_BYTES = 24;
    private static final int FILE_BYTES = 80;
    private static final long NO_DIR = 0xFFFFFFFFL;
    private static final long MAX_TOC = 256L * 1024 * 1024;
    private static final long MAX_PACKAGES = 4096;
    private static final long FC27 = 0x0100C49025D3E000L;
    private static final long FC27_UPDATE = FC27 | 0x800L;

    private NupProbe() {}

    public record Entry(long titleId, long version, int kind, boolean standaloneUpdate,
                        boolean hasExeFs, boolean hasRomFs) {
        public boolean matchesFc27() {
            return kind == 0 && titleId == FC27
                || kind == 1 && (titleId == FC27 || titleId == FC27_UPDATE);
        }
    }

    public record FileExtent(long offset, long storedBytes, long decodedBytes, int codec) {}
    public record Selection(long version, FileExtent main) {}
    private record Package(Entry entry, long exefs) {}
    private record Index(List<Package> packages, long dirsStart, long dirCount, long filesStart,
                         long fileCount, long childrenStart, long childrenSlots,
                         long strings, long stringBytes, long blob, long length) {}

    public static List<Entry> inspect(FileChannel channel) throws IOException {
        List<Entry> result = new ArrayList<>();
        for (Package p : index(channel).packages()) result.add(p.entry());
        return List.copyOf(result);
    }

    /** Resolve exactly the file named main directly below the chosen package's ExeFS index. */
    public static Selection findFc27Main(FileChannel channel) throws IOException {
        Index idx = index(channel);
        Package selected = null;
        for (Package p : idx.packages()) {
            if (!p.entry().matchesFc27() || !p.entry().hasExeFs()) continue;
            if (selected == null || p.entry().version() > selected.entry().version()
                    || p.entry().version() == selected.entry().version()
                       && p.entry().kind() > selected.entry().kind()) selected = p;
            else require(p.entry().version() != selected.entry().version()
                         || p.entry().kind() != selected.entry().kind(),
                         "Ambiguous FC 27 package version");
        }
        if (selected == null) return null;
        ByteBuffer d = read(channel, idx.dirsStart() + selected.exefs() * DIR_BYTES, DIR_BYTES);
        long first = u32(d.getInt(8)), count = u32(d.getInt(12));
        require(first <= idx.childrenSlots() && count <= idx.childrenSlots() - first
                && count <= 65536, "Invalid ExeFS child range");
        Selection match = null;
        for (long i = first; i < first + count; ++i) {
            long node = u32(read(channel, idx.childrenStart() + i * 4, 4).getInt());
            if (node < idx.dirCount()) continue;
            long fileIndex = node - idx.dirCount();
            require(fileIndex < idx.fileCount(), "Invalid ExeFS file index");
            ByteBuffer f = read(channel, idx.filesStart() + fileIndex * FILE_BYTES, FILE_BYTES);
            long name = u32(f.getInt()), len = u32(f.getInt());
            require(name <= idx.stringBytes() && len <= idx.stringBytes() - name, "Invalid filename bounds");
            if (len != 4 || read(channel, idx.strings() + name, 4).getInt() != 0x6E69616D) continue;
            require(match == null, "Duplicate ExeFS main");
            long expanded = f.getLong(), off = f.getLong(), stored = f.getLong();
            int codec = Byte.toUnsignedInt(f.get(0x40));
            require((codec == 0 || codec == 1) && f.get(0x41) == 0, "Unsupported extent codec");
            require(expanded >= 256 && expanded <= (1L << 31)
                    && off >= idx.blob() && off <= idx.length() && (off & 15) == 0
                    && stored > 0 && stored <= idx.length() - off
                    && (codec != 0 || stored == expanded), "Invalid main extent");
            match = new Selection(selected.entry().version(), new FileExtent(off, stored, expanded, codec));
        }
        require(match != null, "ExeFS main not found");
        return match;
    }

    private static Index index(FileChannel channel) throws IOException {
        long length = channel.size();
        require(length >= HEADER_BYTES, "Missing complete NUP header");
        ByteBuffer header = read(channel, 0, HEADER_BYTES);
        require(header.getInt() == 0x0150554E, "Not NUP format 1");
        require(Short.toUnsignedInt(header.getShort()) == HEADER_BYTES, "Unsupported header size");
        require(Short.toUnsignedInt(header.getShort()) == 1, "Unsupported header version");
        long toc = header.getLong();
        long size = header.getLong();
        byte[] expectedHash = new byte[32];
        header.get(expectedHash);
        long blob = header.getLong();
        require(header.getLong() == length, "File size mismatch");
        long packageCount = u32(header.getInt());
        require(header.getInt() == 0, "Unsupported container flags");
        require(packageCount > 0 && packageCount <= MAX_PACKAGES, "Package count outside probe limit");
        require(toc == HEADER_BYTES && size >= TOC_HEADER_BYTES && size <= MAX_TOC
                && toc <= length && size <= length - toc, "Index outside file or probe limit");
        require((blob & 15) == 0 && blob >= toc + size && blob <= length, "Invalid blob offset");

        MessageDigest digest = sha256();
        ByteBuffer block = ByteBuffer.allocate(64 * 1024);
        for (long done = 0; done < size;) {
            int n = (int) Math.min(block.capacity(), size - done);
            block.clear().limit(n);
            fill(channel, toc + done, block);
            block.flip();
            digest.update(block);
            done += n;
        }
        require(MessageDigest.isEqual(expectedHash, digest.digest()), "Index SHA-256 mismatch");

        ByteBuffer index = read(channel, toc, TOC_HEADER_BYTES);
        require(index.getInt() == 0x01434F54, "Invalid TOC magic");
        require(u32(index.getInt()) == packageCount, "Inconsistent package count");
        long dirs = index.getLong(), files = index.getLong();
        long poolOffset = index.getLong(), poolSize = index.getLong();
        require(index.getLong() == 0, "Unsupported TOC flags");
        require(poolOffset >= TOC_HEADER_BYTES && poolOffset <= size
                && poolSize >= 0 && poolSize <= size - poolOffset, "Invalid string pool bounds");
        long packageEnd = TOC_HEADER_BYTES + packageCount * PACKAGE_BYTES;
        require(packageEnd <= poolOffset && dirs >= 0
                && dirs <= (poolOffset - packageEnd) / DIR_BYTES, "Invalid directory table");
        long fileStart = packageEnd + dirs * DIR_BYTES;
        require(files >= 0 && files <= (poolOffset - fileStart) / FILE_BYTES, "Invalid file table");
        require((poolOffset - fileStart - files * FILE_BYTES) % 4 == 0, "Invalid children table alignment");

        List<Package> result = new ArrayList<>((int) packageCount);
        for (long i = 0; i < packageCount; ++i) {
            ByteBuffer pkg = read(channel, toc + TOC_HEADER_BYTES + i * PACKAGE_BYTES, PACKAGE_BYTES);
            long title = pkg.getLong();
            long root = u32(pkg.getInt()), exefs = u32(pkg.getInt()), romfs = u32(pkg.getInt());
            long version = u32(pkg.getInt());
            int kind = Byte.toUnsignedInt(pkg.get());
            int flags = Byte.toUnsignedInt(pkg.get());
            require(kind <= 2 && (flags & ~1) == 0 && (kind == 1 || flags == 0),
                    "Unsupported package kind or flags");
            require(root < dirs && (exefs == NO_DIR || exefs < dirs) && (romfs == NO_DIR || romfs < dirs),
                    "Package references a missing directory");
            require(pkg.getShort() == 0 && pkg.getInt() == 0, "Nonzero package reserved field");
            long meta = pkg.getLong();
            long metaSize = u32(pkg.getInt());
            require(metaSize == 0 ? meta == 0 : meta >= blob && meta <= length && metaSize <= length - meta,
                    "Package metadata outside blob bounds");
            result.add(new Package(new Entry(title, version, kind, (flags & 1) != 0,
                                        exefs != NO_DIR, romfs != NO_DIR), exefs));
        }
        long children = fileStart + files * FILE_BYTES;
        return new Index(List.copyOf(result), toc + packageEnd, dirs, toc + fileStart, files,
                         toc + children, (poolOffset - children) / 4, toc + poolOffset, poolSize, blob, length);
    }

    private static long u32(int n) { return Integer.toUnsignedLong(n); }

    private static ByteBuffer read(FileChannel ch, long pos, int n) throws IOException {
        ByteBuffer b = ByteBuffer.allocate(n).order(ByteOrder.LITTLE_ENDIAN);
        fill(ch, pos, b);
        b.flip();
        return b;
    }

    private static void fill(FileChannel ch, long pos, ByteBuffer b) throws IOException {
        while (b.hasRemaining()) {
            int n = ch.read(b, pos + b.position());
            if (n <= 0) throw new EOFException("Truncated NUP or non-seekable input");
        }
    }

    private static void require(boolean condition, String reason) throws IOException {
        if (!condition) throw new IOException(reason);
    }

    private static MessageDigest sha256() {
        try { return MessageDigest.getInstance("SHA-256"); }
        catch (NoSuchAlgorithmException e) { throw new IllegalStateException(e); }
    }

    public static void main(String[] args) throws IOException {
        if (args.length != 1) throw new IllegalArgumentException("Usage: NupProbe <local-file.nup>");
        try (FileChannel input = FileChannel.open(Path.of(args[0]), StandardOpenOption.READ)) {
            for (Entry e : inspect(input)) {
                System.out.printf("%016X contentVersion=%d kind=%d exefs=%s romfs=%s fc27=%s%n",
                        e.titleId(), e.version(), e.kind(), e.hasExeFs(), e.hasRomFs(), e.matchesFc27());
            }
        }
    }
}
