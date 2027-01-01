/* SPDX-License-Identifier: GPL-2.0-or-later
   Copyright (C) 2005-2026 Fosters */

package io.github.pacifi3d;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.os.Bundle;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;

/** Shows the licenses, which android/build.gradle collects. */
public class LicensesActivity extends Activity {
    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);

        TextView text = new TextView(this);
        int space = Math.round(16 * getResources().getDisplayMetrics().density);
        text.setPadding(space, space, space, space);
        text.setTypeface(Typeface.MONOSPACE); // they are laid out for it
        text.setTextSize(13);
        text.setTextColor(Color.LTGRAY);
        text.setText(read("licenses.txt"));

        ScrollView page = new ScrollView(this);
        page.setFitsSystemWindows(true); // not under the camera or the clock
        page.addView(text);
        setContentView(page);
    }

    private String read(String name) {
        try (InputStream in = getAssets().open(name)) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] part = new byte[8192];
            int length;

            while ((length = in.read(part)) > 0) out.write(part, 0, length);
            return out.toString("UTF-8");
        } catch (IOException e) {
            return e.toString();
        }
    }
}
