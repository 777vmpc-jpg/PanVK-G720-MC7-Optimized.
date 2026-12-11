package mc7.fc27;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** Bounded interpreter for the bundled synthetic AArch64 ELF only. No native guest execution. */
public final class Arm64Smoke {
    private Arm64Smoke() {}
    public record Result(long value, int instructions, int yields) {}

    public static Result run(byte[] elf) throws IOException {
        if (elf.length < 64 || elf.length > 1024 * 1024) throw new IOException("Invalid ELF size");
        ByteBuffer b = ByteBuffer.wrap(elf).order(ByteOrder.LITTLE_ENDIAN);
        check(b.getInt(0) == 0x464c457f && b.get(4) == 2 && b.get(5) == 1
                && b.get(6) == 1 && b.getShort(16) == 2 && b.getShort(18) == 183
                && b.getInt(20) == 1, "Expected little-endian AArch64 ELF64 executable");
        long entry = b.getLong(24), table = b.getLong(32);
        int stride = Short.toUnsignedInt(b.getShort(54)), count = Short.toUnsignedInt(b.getShort(56));
        check(table >= 64 && table <= elf.length && stride == 56 && count > 0 && count <= 64
                && (long) count * stride <= elf.length - table, "Invalid program headers");
        check(entry >= 0 && (entry & 3) == 0, "Invalid entry");
        int pc = -1, end = -1;
        for (int n = 0; n < count; n++) {
            int at = (int) table + n * stride;
            if (b.getInt(at) != 1) continue;
            int flags = b.getInt(at + 4);
            long off = b.getLong(at + 8), va = b.getLong(at + 16);
            long size = b.getLong(at + 32), mem = b.getLong(at + 40);
            check(off >= 0 && off <= elf.length && size >= 0 && size <= elf.length - off
                    && va >= 0 && mem >= size && mem <= Long.MAX_VALUE - va, "Invalid load segment");
            if ((flags & 1) == 0 || entry < va || size < 4 || entry - va > size - 4) continue;
            check((flags & 2) == 0 && pc == -1, "Writable or ambiguous entry segment");
            pc = (int) (off + entry - va);
            end = (int) (off + size);
        }
        check(pc >= 0, "Entry is not in file-backed executable memory");

        long[] x = new long[31];
        int yields = 0;
        for (int step = 1; step <= 256 && pc <= end - 4; step++, pc += 4) {
            int op = b.getInt(pc), rd = op & 31, rn = (op >>> 5) & 31;
            if ((op & 0xff800000) == 0xd2800000 && rd < 31) {
                x[rd] = ((long) ((op >>> 5) & 0xffff)) << (((op >>> 21) & 3) * 16); // MOVZ Xd
            } else if ((op & 0xff800000) == 0x91000000 && rd < 31 && rn < 31) {
                int immediate = (op >>> 10) & 0xfff;
                x[rd] = x[rn] + ((op & (1 << 22)) == 0 ? immediate : immediate << 12); // ADD Xd, Xn, imm
            } else if ((op & 0xffe0001f) == 0xd4000001) {
                int svc = (op >>> 5) & 0xffff;
                if (svc == 7) return new Result(x[1], step, yields); // guest-only exit. X1 is a test convention.
                if (svc == 11 && x[0] == 0) ++yields; // virtual zero-duration SleepThread; no host syscall.
                else throw new IOException("Unsupported guest SVC " + svc);
            } else {
                throw new IOException(String.format("Unsupported synthetic instruction %08x", op));
            }
        }
        throw new IOException("Synthetic program did not exit within its code and step limits");
    }

    private static void check(boolean ok, String message) throws IOException {
        if (!ok) throw new IOException(message);
    }
}
