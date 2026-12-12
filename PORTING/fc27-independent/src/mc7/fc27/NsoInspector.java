package mc7.fc27;

import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Locale;
import java.util.Arrays;
import java.util.Comparator;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

/** Streaming NSO0 header and bounded .text preview. Never maps executable memory. */
public final class NsoInspector {
    private static final int HEADER = 256;
    private static final int PREVIEW = 64;
    private static final long MAX_SKIP = 8L * 1024 * 1024;
    private NsoInspector() {}

    public record Segment(long fileOffset, long memoryOffset, long size, long stored, String compression) {}
    public record Report(String buildId, Segment text, Segment rodata, Segment data, long bss,
                         int previewBytes, String previewStatus) {}

    @FunctionalInterface
    public interface ZbicDecoder {
        void decode(InputStream input, long stored, long decoded, java.io.OutputStream output) throws IOException;
    }

    public static String verify(InputStream input, long nsoLength, ZbicDecoder zbic) throws IOException {
        return decode(input, nsoLength, zbic, null);
    }

    /** Image is caller-owned and must be discarded if decoding or hashing fails. */
    static String decode(InputStream input, long nsoLength, ZbicDecoder zbic, NsoGuestImage image) throws IOException {
        byte[] h = new byte[HEADER];
        readExact(input, h, 0, HEADER);
        ByteBuffer n = ByteBuffer.wrap(h).order(ByteOrder.LITTLE_ENDIAN);
        require(nsoLength >= HEADER && n.getInt(0) == 0x304F534E, "ExeFS main is not NSO0");
        long flags = u32(n, 12);
        require((flags & ~255L) == 0, "Unsupported NSO flags");
        Segment[] segments = {segment(n, flags, 0, nsoLength), segment(n, flags, 1, nsoLength), segment(n, flags, 2, nsoLength)};
        require(segments[0].size() >= 4 && (segments[0].memoryOffset() & 3) == 0, "Missing aligned NSO code");
        long bss = u32(n, 0x3c);
        long total = bss;
        for (int i = 0; i < segments.length; ++i) {
            Segment a = segments[i];
            total += a.size();
            long end = a.memoryOffset() + a.size() + (i == 2 ? bss : 0);
            require(end <= 1L << 32, "NSO virtual extent outside address span");
            if (end == a.memoryOffset()) continue;
            for (int j = i + 1; j < segments.length; ++j) {
                Segment b = segments[j];
                long bend = b.memoryOffset() + b.size() + (j == 2 ? bss : 0);
                require(bend == b.memoryOffset() || end <= b.memoryOffset() || bend <= a.memoryOffset(),
                        "Overlapping NSO virtual extents");
            }
        }
        require(total <= 512L * 1024 * 1024 && nsoLength <= 640L * 1024 * 1024, "NSO exceeds verification budget");
        if (image != null) image.begin(segments, bss);
        Integer[] order = {0, 1, 2};
        Arrays.sort(order, Comparator.comparingLong(i -> segments[i].fileOffset()));
        long pos = HEADER;
        StringBuilder summary = new StringBuilder();
        String[] names = {".text", ".rodata", ".data"};
        for (int i : order) {
            Segment a = segments[i];
            if (a.size() == 0) continue;
            require(a.fileOffset() >= pos && a.fileOffset() - pos <= MAX_SKIP,
                    "Overlapping NSO file extents or excessive padding");
            skipExact(input, a.fileOffset() - pos);
            var sink = new SegmentDigest(a.size(), image, a.memoryOffset());
            switch (a.compression()) {
                case "RAW": {
                    byte[] chunk = new byte[65536];
                    for (long left = a.size(); left > 0;) {
                        int count = (int) Math.min(left, chunk.length);
                        readExact(input, chunk, 0, count);
                        sink.write(chunk, 0, count);
                        left -= count;
                    }
                    break;
                }
                case "LZ4": decodeLz4Full(input, a.stored(), a.size(), sink); break;
                case "ZBIC": zbic.decode(input, a.stored(), a.size(), sink); break;
                default: throw new IOException("Unsupported NSO compression");
            }
            require(sink.count == a.size(), "NSO decoded length mismatch: " + names[i]);
            byte[] actual = sink.digest.digest();
            boolean expected = (flags & (1L << (i + 3))) != 0;
            if (expected) {
                int hashAt = 0xa0 + i * 32;
                require(MessageDigest.isEqual(actual, Arrays.copyOfRange(h, hashAt, hashAt + 32)),
                        "SHA-256 do NSO não confere: " + names[i]);
            }
            summary.append(names[i]).append(": ").append(a.size()).append(" bytes (")
                   .append(a.compression()).append("), ").append(expected ? "SHA-256 confere" : "sem hash no cabeçalho")
                   .append('\n');
            pos = a.fileOffset() + a.stored();
        }
        if (image != null) image.seal();
        return summary.toString();
    }

    private static final class SegmentDigest extends java.io.OutputStream {
        final MessageDigest digest;
        final long expected;
        long count;
        final NsoGuestImage image;
        final long guestOffset;
        SegmentDigest(long expected, NsoGuestImage image, long guestOffset) {
            this.expected = expected;
            this.image = image;
            this.guestOffset = guestOffset;
            try { digest = MessageDigest.getInstance("SHA-256"); }
            catch (NoSuchAlgorithmException e) { throw new AssertionError(e); }
        }
        @Override public void write(int value) throws IOException {
            require(count < expected, "NSO output exceeds header");
            write(new byte[]{(byte) value}, 0, 1);
        }
        @Override public void write(byte[] b, int off, int n) throws IOException {
            require(n >= 0 && n <= expected - count, "NSO output exceeds header");
            if (image != null) image.append(guestOffset + count, b, off, n);
            digest.update(b, off, n); count += n;
        }
    }

    private static void decodeLz4Full(InputStream input, long stored, long size, SegmentDigest out) throws IOException {
        Block b = new Block(input, stored);
        byte[] ring = new byte[65536];
        long at = 0;
        while (b.left > 0) {
            int token = b.octet();
            long literal = b.length(token >>> 4, size - at);
            require(literal <= b.left, "LZ4 literal outside block");
            for (long j = 0; j < literal; ++j) {
                ring[(int) at & 65535] = (byte) b.octet();
                if ((++at & 65535) == 0) out.write(ring);
            }
            if (b.left == 0) break;
            require(size - at >= 4, "LZ4 unexpected match");
            int distance = b.octet() | b.octet() << 8;
            require(distance != 0 && distance <= at, "Invalid LZ4 distance");
            long match = b.length(token & 15, size - at - 4) + 4;
            for (long j = 0; j < match; ++j) {
                ring[(int) at & 65535] = ring[(int) (at - distance) & 65535];
                if ((++at & 65535) == 0) out.write(ring);
            }
        }
        if ((at & 65535) != 0) out.write(ring, 0, (int) at & 65535);
    }

    public static Report inspect(InputStream input, long nsoLength) throws IOException {
        require(nsoLength >= HEADER, "NSO shorter than its header");
        byte[] h = new byte[HEADER];
        readExact(input, h, 0, h.length);
        ByteBuffer n = ByteBuffer.wrap(h).order(ByteOrder.LITTLE_ENDIAN);
        require(n.getInt(0) == 0x304F534E, "ExeFS main is not NSO0");
        long flags = u32(n, 12);
        require((flags & ~255L) == 0, "Unsupported NSO flags");
        Segment text = segment(n, flags, 0, nsoLength);
        Segment ro = segment(n, flags, 1, nsoLength);
        Segment data = segment(n, flags, 2, nsoLength);
        require(text.size() >= 4 && (text.memoryOffset() & 3) == 0, "Missing aligned NSO code");
        long bss = u32(n, 0x3c);
        require(data.memoryOffset() + data.size() + bss <= (1L << 32), "NSO BSS outside address span");
        StringBuilder build = new StringBuilder(64);
        for (int i = 0x40; i < 0x60; ++i) build.append(String.format(Locale.ROOT, "%02x", Byte.toUnsignedInt(h[i])));
        if (text.compression().equals("ZBIC"))
            return new Report(build.toString(), text, ro, data, bss, 0, "ZBIC interno: decodificador ainda não implementado.");
        long skip = text.fileOffset() - HEADER;
        if (skip > MAX_SKIP)
            return new Report(build.toString(), text, ro, data, bss, 0, "Posição do código além do limite deste teste.");
        skipExact(input, skip);
        byte[] decoded = new byte[(int) Math.min(PREVIEW, text.size())];
        if (text.compression().equals("LZ4")) decodeLz4Prefix(input, text.stored(), text.size(), decoded);
        else readExact(input, decoded, 0, decoded.length);
        return new Report(build.toString(), text, ro, data, bss, decoded.length,
                          "Prefixo .text lido. Carregamento completo e hashes dos segmentos ainda não verificados.");
    }

    private static Segment segment(ByteBuffer h, long flags, int i, long length) throws IOException {
        int p = 0x10 + i * 0x10;
        long file = u32(h, p), mem = u32(h, p + 4), size = u32(h, p + 8);
        boolean compressed = (flags & (1L << i)) != 0;
        long stored = compressed ? u32(h, 0x60 + i * 4) : size;
        require(size == 0 ? stored == 0 : file >= HEADER && file <= length
                && stored > 0 && stored <= length - file && size <= (1L << 32) - mem,
                "Invalid bounds for NSO segment " + i);
        return new Segment(file, mem, size, stored, !compressed ? "RAW" : (flags & 128) != 0 ? "ZBIC" : "LZ4");
    }

    private static final class Block {
        final InputStream in;
        long left;
        Block(InputStream input, long size) { in = input; left = size; }
        int octet() throws IOException {
            if (left == 0) throw new EOFException("Truncated LZ4 block");
            int b = in.read();
            if (b < 0) throw new EOFException("Truncated LZ4 stream");
            --left;
            return b;
        }
        long length(int token, long cap) throws IOException {
            long n = token;
            if (token == 15) {
                int ext;
                do {
                    ext = octet();
                    n += ext;
                    require(n <= cap, "LZ4 length exceeds declared output");
                } while (ext == 255);
            }
            require(n <= cap, "LZ4 length exceeds declared output");
            return n;
        }
    }

    static void decodeLz4Prefix(InputStream input, long stored, long raw, byte[] dst) throws IOException {
        Block in = new Block(input, stored);
        int at = 0;
        while (at < dst.length) {
            int token = in.octet();
            long literal = in.length(token >>> 4, raw - at);
            require(literal <= in.left, "LZ4 literal outside block");
            for (long i = 0; i < literal && at < dst.length; ++i) dst[at++] = (byte) in.octet();
            if (at == dst.length) break;
            int distance = in.octet() | in.octet() << 8;
            require(distance > 0 && distance <= at, "Invalid LZ4 match distance");
            long match = in.length(token & 15, raw - at) + 4;
            require(match <= raw - at, "LZ4 match exceeds output");
            for (long i = 0; i < match && at < dst.length; ++i) { dst[at] = dst[at - distance]; ++at; }
        }
    }

    private static void skipExact(InputStream in, long length) throws IOException {
        byte[] scratch = new byte[16384];
        while (length > 0) {
            int n = (int) Math.min(length, scratch.length);
            readExact(in, scratch, 0, n);
            length -= n;
        }
    }
    private static void readExact(InputStream in, byte[] b, int offset, int n) throws IOException {
        while (n > 0) {
            int read = in.read(b, offset, n);
            if (read <= 0) throw new EOFException("Truncated NSO stream");
            offset += read; n -= read;
        }
    }
    private static long u32(ByteBuffer b, int p) { return Integer.toUnsignedLong(b.getInt(p)); }
    private static void require(boolean ok, String msg) throws IOException { if (!ok) throw new IOException(msg); }
}
