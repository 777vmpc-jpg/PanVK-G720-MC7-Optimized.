package mc7.fc27;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.widget.Button;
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
        intro.setText("Runtime independente do FC 27\nDiagnóstico: esta versão ainda não inicia o jogo.");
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
                var entries = NupProbe.inspect(in.getChannel());
                var out = new StringBuilder("Índice .nup verificado.\n");
                boolean fc27 = false;
                for (var e : entries) {
                    fc27 |= e.matchesFc27();
                    if (e.matchesFc27()) out.append(String.format(Locale.ROOT,
                        "FC 27: %016X, versão %d, ExeFS %s, RomFS %s.\n",
                        e.titleId(), e.version(), e.hasExeFs() ? "sim" : "não", e.hasRomFs() ? "sim" : "não"));
                }
                if (!fc27) out.append("Este arquivo não contém uma base ou atualização reconhecida do FC 27.\n");
                return out.append("Nenhum código ou dado do jogo foi executado.").toString();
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
            catch (IOException | RuntimeException e) {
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
