package mc7.fc27;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.view.WindowInsets;
import android.widget.Button;
import com.github.luben.zstd.ZstdInputStream;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.IOException;
import java.util.Locale;

public final class MainActivity extends Activity {
    private static final int PICK_NUP = 27;
    private TextView report;
    private Button smoke;
    private boolean busy;

    private static native String runVulkanSmoke(int value);

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.VERTICAL);
        int padding = (int) (20 * getResources().getDisplayMetrics().density);
        body.setPadding(padding, padding, padding, padding);
        TextView intro = new TextView(this);
        intro.setText("Runtime independente do FC 27 v0.3\nVerificação do executável. Esta versão ainda não inicia o jogo.");
        body.addView(intro);
        Button pick = new Button(this);
        pick.setText("Selecionar .nup local");
        pick.setOnClickListener(view -> {
            Intent action = new Intent(Intent.ACTION_OPEN_DOCUMENT).setType("*/*")
                    .addCategory(Intent.CATEGORY_OPENABLE);
            startActivityForResult(action, PICK_NUP);
        });
        body.addView(pick);
        smoke = new Button(this);
        smoke.setText("Testar ARM64 e Vulkan");
        smoke.setOnClickListener(view -> combinedSmoke());
        body.addView(smoke);
        report = new TextView(this);
        report.setTextIsSelectable(true);
        body.addView(report);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(body);
        scroll.setOnApplyWindowInsetsListener((view, windowInsets) -> {
            var bars = windowInsets.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
            view.setPadding(bars.left, bars.top, bars.right, bars.bottom);
            return windowInsets;
        });
        setContentView(scroll);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK_NUP || result != RESULT_OK || data == null || data.getData() == null) return;
        Uri file = data.getData();
        runCheck(() -> {
            ParcelFileDescriptor fd = getContentResolver().openFileDescriptor(file, "r");
            if (fd == null) throw new IOException("Não foi possível abrir o arquivo.");
            try (ParcelFileDescriptor.AutoCloseInputStream in = new ParcelFileDescriptor.AutoCloseInputStream(fd)) {
                var channel = in.getChannel();
                var selected = NupProbe.findFc27Main(channel);
                if (selected == null) return "O índice .nup passou, mas não contém um pacote FC 27 com ExeFS.";
                var extent = selected.main();
                NsoInspector.Report nso;
                try (var raw = new ExtentInput(channel, extent)) {
                    if (extent.codec() == 1) {
                        try (var decoded = new ZstdInputStream(raw)) {
                            decoded.setLongMax(27);
                            nso = NsoInspector.inspect(decoded, extent.decodedBytes());
                        }
                    } else {
                        nso = NsoInspector.inspect(raw, extent.decodedBytes());
                    }
                }
                String verification;
                try (var raw = new ExtentInput(channel, extent)) {
                    if (extent.codec() == 1) {
                        try (var decoded = new ZstdInputStream(raw)) {
                            decoded.setLongMax(27);
                            verification = NsoInspector.verify(new java.io.BufferedInputStream(decoded, 65536), extent.decodedBytes(), ZbicStream::decode);
                        }
                    } else {
                        verification = NsoInspector.verify(new java.io.BufferedInputStream(raw, 65536), extent.decodedBytes(), ZbicStream::decode);
                    }
                }
                return String.format(Locale.ROOT,
                    "FC 27 / atualização %d\nExeFS/main: NSO0 (%s no contêiner)\nBuild ID: %s\n"
                    + "%sBSS: %d bytes (validado pelo cabeçalho)\nO executável não foi iniciado.",
                    selected.version(), extent.codec() == 1 ? "Zstd" : "RAW", nso.buildId(),
                    verification, nso.bss());
            }
        });
    }

    private void combinedSmoke() {
        runCheck(() -> {
            Arm64Smoke.Result cpu;
            try (var fixture = getAssets().open("arm64-smoke.elf")) {
                cpu = Arm64Smoke.run(fixture.readAllBytes());
            }
            if (cpu.value() != 42 || cpu.yields() != 1) throw new IOException("Resultado ARM64 inesperado");
            try {
                System.loadLibrary("fc27vk");
                return "ARM64 sintético: OK (" + cpu.instructions() + " instruções)\n"
                        + runVulkanSmoke((int) cpu.value());
            } catch (UnsatisfiedLinkError e) {
                return "ARM64 sintético: OK.\nVulkan indisponível: " + e.getClass().getSimpleName();
            }
        });
    }

    private interface Check { String run() throws IOException; }

    private void runCheck(Check task) {
        if (busy) return;
        busy = true;
        smoke.setEnabled(false);
        report.setText("Verificando…");
        new Thread(() -> {
            String result;
            try { result = task.run(); }
            catch (IOException | RuntimeException | UnsatisfiedLinkError e) {
                result = "Não foi possível concluir: " + e.getMessage();
            }
            final String message = result;
            runOnUiThread(() -> {
                if (isFinishing() || isDestroyed()) return;
                report.setText(message);
                busy = false;
                smoke.setEnabled(true);
            });
        }, "fc27-check").start();
    }
}
