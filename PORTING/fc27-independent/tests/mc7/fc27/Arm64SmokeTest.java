package mc7.fc27;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;

public final class Arm64SmokeTest {
    public static void main(String[] args) throws Exception {
        byte[] elf = Files.readAllBytes(Path.of(args[0]));
        var r = Arm64Smoke.run(elf);
        if (r.value() != 42 || r.instructions() != 5 || r.yields() != 1) throw new AssertionError(r.toString());
        rejected(Arrays.copyOf(elf, 63));
        elf[18] = 0x3e;
        rejected(elf);
        System.out.println("PASS: synthetic ARM64 ELF, arithmetic, two guest SVCs, rejected broken inputs");
    }

    private static void rejected(byte[] elf) throws Exception {
        try { Arm64Smoke.run(elf); }
        catch (IOException expected) { return; }
        throw new AssertionError("bad ELF was accepted");
    }
}
