package com.milangmchess.oex;
import android.app.Activity;
import android.os.Bundle;
import android.widget.TextView;
public class DummyActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        TextView tv = new TextView(this);
        tv.setPadding(60, 120, 60, 60);
        tv.setTextSize(18);
        tv.setText("MilanGMchees 0.4 OEX je instaliran!\n\nOtvori Chessis -> Engines -> OEX i izaberi MilanGMchees 0.4.");
        setContentView(tv);
    }
}
