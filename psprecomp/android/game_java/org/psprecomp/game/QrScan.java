package org.psprecomp.game;

import android.Manifest;
import android.app.Activity;
import android.app.Dialog;
import android.app.DialogFragment;
import android.content.DialogInterface;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.hardware.Camera;
import android.os.Bundle;
import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.TextView;

import org.libsdl.app.SDLActivity;

import java.util.Arrays;
import java.util.List;

/** Settings > Mods > Share Mods > Scan QR Code (runtime/src/psp_qr_scan.cpp calls the static methods through JNI): the
 * camera's picture over the game until it shows a QR code. Asks for the camera permission the first time.
 * The old Camera API: one preview callback with a grey plane is all this needs, and every Android version has it. */
@SuppressWarnings("deprecation")
public class QrScan extends DialogFragment implements SurfaceHolder.Callback, Camera.PreviewCallback {
    private static final int REQ = 0x5A7F;
    private static volatile String sResult = "";   // "" while open; "!cancel", "!error <text>" or "=<the code's text>"
    private Camera cam;
    private SurfaceView view;
    private int w, h;
    private volatile boolean busy, ended;

    private static native String decode(byte[] grey, int w, int h);   // psp_android.cpp

    public static String available() {
        Activity a = (Activity) SDLActivity.getContext();
        if (a == null || !a.getPackageManager().hasSystemFeature(PackageManager.FEATURE_CAMERA_ANY)) return "no";
        try {   // the headset's app does not ask for the camera
            String[] p = a.getPackageManager().getPackageInfo(a.getPackageName(), PackageManager.GET_PERMISSIONS).requestedPermissions;
            return p != null && Arrays.asList(p).contains(Manifest.permission.CAMERA) ? "yes" : "no";
        } catch (Exception e) {
            return "no";
        }
    }

    public static String start() {
        final Activity a = (Activity) SDLActivity.getContext();
        if (a == null) return "no activity";
        sResult = "";
        a.runOnUiThread(new Runnable() {
            @Override public void run() {
                try {
                    a.getFragmentManager().beginTransaction().add(new QrScan(), "psprecomp_qr").commitAllowingStateLoss();
                } catch (Exception e) {
                    sResult = "!error The camera cannot be opened";
                }
            }
        });
        return "ok";
    }

    public static String poll() { return sResult; }

    private void end(String result) {
        if (ended) return;
        ended = true;
        close();
        sResult = result;
        dismissAllowingStateLoss();
    }

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        setStyle(STYLE_NO_FRAME, android.R.style.Theme_Black_NoTitleBar_Fullscreen);
        if (state != null) { end("!cancel"); return; }   // Android ended the app meanwhile
        if (getActivity().checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[] {Manifest.permission.CAMERA}, REQ);
    }

    @Override public void onRequestPermissionsResult(int req, String[] names, int[] granted) {
        if (req != REQ) return;
        if (granted.length > 0 && granted[0] == PackageManager.PERMISSION_GRANTED) open();
        else end("!error The game may not use the camera. Android's settings for this app can allow it");
    }

    @Override public View onCreateView(LayoutInflater inflater, ViewGroup parent, Bundle state) {
        FrameLayout f = new FrameLayout(getActivity());
        f.setBackgroundColor(Color.BLACK);
        view = new SurfaceView(getActivity());
        view.getHolder().addCallback(this);
        f.addView(view, new FrameLayout.LayoutParams(-1, -1, Gravity.CENTER));
        TextView t = new TextView(getActivity());
        t.setText("Point the camera at the code on the sending device. Tap to cancel.");
        t.setTextColor(Color.WHITE);
        t.setTextSize(18);
        t.setGravity(Gravity.CENTER);
        t.setPadding(24, 16, 24, 16);
        t.setBackgroundColor(0xA0000000);
        f.addView(t, new FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM));
        f.setOnClickListener(new View.OnClickListener() { @Override public void onClick(View v) { end("!cancel"); } });
        return f;
    }

    @Override public void onCancel(DialogInterface d) { end("!cancel"); }   // Back
    @Override public void onPause() { super.onPause(); close(); }
    @Override public void onResume() { super.onResume(); open(); }
    @Override public void onDestroy() { close(); if (!ended) { ended = true; sResult = "!cancel"; } super.onDestroy(); }
    @Override public void surfaceCreated(SurfaceHolder s) { open(); }
    @Override public void surfaceChanged(SurfaceHolder s, int f, int sw, int sh) { }
    @Override public void surfaceDestroyed(SurfaceHolder s) { close(); }

    private void open() {
        if (ended || cam != null || view == null || !isResumed() || !view.getHolder().getSurface().isValid()) return;
        if (getActivity().checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) return;   // the question is still open
        try {
            int n = Camera.getNumberOfCameras(), id = 0;
            Camera.CameraInfo info = new Camera.CameraInfo();
            for (int i = n - 1; i >= 0; i--) { Camera.getCameraInfo(i, info); if (info.facing == Camera.CameraInfo.CAMERA_FACING_BACK) id = i; }   // the first on the back
            Camera.getCameraInfo(id, info);
            cam = Camera.open(id);
            Camera.Parameters p = cam.getParameters();
            Camera.Size best = null;   // near 1280x720: enough for the code, quick to read
            for (Camera.Size s : p.getSupportedPreviewSizes()) if (best == null || Math.abs(s.width * s.height - 1280 * 720) < Math.abs(best.width * best.height - 1280 * 720)) best = s;
            p.setPreviewSize(best.width, best.height);
            List<String> focus = p.getSupportedFocusModes();
            if (focus != null && focus.contains(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE)) p.setFocusMode(Camera.Parameters.FOCUS_MODE_CONTINUOUS_PICTURE);
            cam.setParameters(p);
            w = best.width; h = best.height;
            int turn = getActivity().getWindowManager().getDefaultDisplay().getRotation();
            int deg = turn == Surface.ROTATION_90 ? 90 : turn == Surface.ROTATION_180 ? 180 : turn == Surface.ROTATION_270 ? 270 : 0;
            int rot = info.facing == Camera.CameraInfo.CAMERA_FACING_FRONT ? (720 - info.orientation - deg) % 360 : (info.orientation - deg + 360) % 360;
            cam.setDisplayOrientation(rot);
            View box = (View) view.getParent();   // the picture's own shape, as large as fits
            float aspect = rot % 180 == 0 ? (float) w / h : (float) h / w;
            int bw = box.getWidth(), bh = box.getHeight();
            if (bw > 0 && bh > 0) view.setLayoutParams(new FrameLayout.LayoutParams(Math.min(bw, (int) (bh * aspect)), Math.min(bh, (int) (bw / aspect)), Gravity.CENTER));
            cam.setPreviewDisplay(view.getHolder());
            cam.setPreviewCallback(this);
            cam.startPreview();
        } catch (Exception e) {
            end("!error The camera cannot be opened");
        }
    }

    private void close() {
        if (cam == null) return;
        cam.setPreviewCallback(null);
        cam.stopPreview();
        cam.release();
        cam = null;
    }

    @Override public void onPreviewFrame(final byte[] d, Camera c) {   // NV21: the grey plane comes first
        if (busy || ended) return;
        busy = true;
        final int fw = w, fh = h;
        new Thread(new Runnable() {
            @Override public void run() {
                final String t = decode(d, fw, fh);
                busy = false;
                final Activity a = getActivity();
                if (t != null && a != null) a.runOnUiThread(new Runnable() { @Override public void run() { end("=" + t); } });
            }
        }).start();
    }
}
