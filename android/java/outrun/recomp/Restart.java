package outrun.recomp;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;

/** An empty window in a process of its own: opens the game again once the old process is gone (5 s at most). */
public class Restart extends Activity {
    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        final int pid = getIntent().getIntExtra("pid", 0);
        final Handler handler = new Handler(Looper.getMainLooper());
        handler.postDelayed(new Runnable() {
            int tries = 0;
            public void run() {
                if (pid > 0 && tries++ < 20 && new java.io.File("/proc/" + pid).exists()) {
                    handler.postDelayed(this, 250);
                    return;
                }
                startActivity(new Intent(Restart.this, Game.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
                finish();
            }
        }, 500);
    }
}
