package mc7.fc27;

import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/** One sized, window-limited ZBIC frame; no game bytes are executed. */
final class ZbicStream {
    private static final int CHUNK = 64 * 1024;
    private static native long create() throws IOException;
    private static native void close(long ctx);
    private static native long step(long ctx, byte[] in, int off, int len, byte[] out) throws IOException;

    static void decode(InputStream in, long stored, long decoded, OutputStream sink) throws IOException {
        if (stored < 4 || decoded <= 0) throw new IOException("Tamanho ZBIC inválido");
        System.loadLibrary("fc27zbic");
        long ctx = create();
        try {
            byte[] input = new byte[CHUNK], output = new byte[CHUNK];
            long remaining = stored, total = 0;
            int off = 0, size = 0;
            boolean first = true;
            for (;;) {
                if (off == size && remaining > 0) {
                    size = (int) Math.min(remaining, input.length);
                    for (int pos = 0; pos < size;) {
                        int n = in.read(input, pos, size - pos);
                        if (n <= 0) throw new EOFException("Segmento ZBIC truncado");
                        pos += n;
                    }
                    off = 0;
                    remaining -= size;
                    if (first && (input[0] != 'Z' || input[1] != 'B' || input[2] != 'I' || input[3] != 'C'))
                        throw new IOException("Assinatura ZBIC ausente na posição do segmento");
                    first = false;
                }
                long result = step(ctx, input, off, size - off, output);
                int consumed = (int) (result >>> 32), made = (int) ((result & 0xffff_ffffL) >>> 1);
                if (made > decoded - total) throw new IOException("ZBIC maior que a seção declarada");
                sink.write(output, 0, made);
                total += made;
                off += consumed;
                if ((result & 1L) != 0) {
                    if (total != decoded || off != size || remaining != 0)
                        throw new IOException("Tamanho ZBIC não confere com o NSO");
                    return;
                }
                if (consumed == 0 && made == 0) throw new EOFException("Fluxo ZBIC incompleto");
            }
        } finally { close(ctx); }
    }

    private ZbicStream() {}
}
