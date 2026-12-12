package mc7.fc27;

import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.Locale;

/** Streaming NSO0 header and bounded .text preview. Never maps executable memory. */
public final class NsoInspector {
    private static final int HEADER = 256;
    private static final int PREVIEW = 64;
    private static final long MAX_SKIP = 8L * 1024 * 1024;
    private NsoInspector() {}

    public record Segment(long fileOffset, long memoryOffset, long size, long stored, String compression) {}
    public record Report(String buildId, Segment text, Segment rodata, Segment data, long bss,
                         int previewBytes, String previewStatus) {}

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
