package mc7.fc27;

import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.util.Objects;

/** A positional stream over a range of a caller-owned seekable file. */
public final class ExtentInput extends InputStream {
    private final FileChannel channel;
    private long position, remaining;
    private final byte[] single = new byte[1];

    public ExtentInput(FileChannel channel, NupProbe.FileExtent extent) throws IOException {
        this.channel = Objects.requireNonNull(channel);
        position = extent.offset();
        remaining = extent.storedBytes();
        long size = channel.size();
        if (position < 0 || position > size || remaining < 0 || remaining > size - position)
            throw new IOException("Extent outside input file");
    }

    @Override public int read() throws IOException {
        return read(single, 0, 1) < 0 ? -1 : Byte.toUnsignedInt(single[0]);
    }

    @Override public int read(byte[] dest, int off, int len) throws IOException {
        Objects.checkFromIndexSize(off, len, dest.length);
        if (len == 0) return 0;
        if (remaining == 0) return -1;
        int got = channel.read(ByteBuffer.wrap(dest, off, (int) Math.min(remaining, len)), position);
        if (got <= 0) throw new IOException("Truncated file extent");
        position += got;
        remaining -= got;
        return got;
    }
}
