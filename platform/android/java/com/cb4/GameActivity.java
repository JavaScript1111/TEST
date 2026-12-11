package com.cb4;

import android.app.NativeActivity;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.hardware.display.DisplayManager;
import android.hardware.display.VirtualDisplay;
import android.media.MediaRecorder;
import android.media.projection.MediaProjection;
import android.media.projection.MediaProjectionManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.provider.MediaStore;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewTreeObserver;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.TextView;
import android.widget.FrameLayout;
import android.widget.Toast;
import java.io.File;
import java.io.IOException;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import java.net.Proxy;
import java.net.ProxySelector;
import java.net.SocketAddress;
import java.net.URI;
import java.util.Collections;
import java.util.List;

public final class GameActivity extends NativeActivity {

    private static boolean nativeReady;
    static {
        ProxySelector.setDefault(new ProxySelector() {
            @Override
            public List<Proxy> select(URI uri) {
                return Collections.singletonList(Proxy.NO_PROXY);
            }
            @Override
            public void connectFailed(URI uri, SocketAddress sa, IOException ioe) {
            }
        });
        try {
            System.loadLibrary("cb_game");
            nativeReady = true;
        } catch (UnsatisfiedLinkError error) {
            nativeReady = false;
        }
    }

    private static final String POST_NOTIFICATIONS = "android.permission.POST_NOTIFICATIONS";
    private static final int REQUEST_NOTIFICATIONS = 4201;
    private static final int REQUEST_SCREEN_CAPTURE = 4205;
    private static GameActivity activeInstance;

    private StartupLoadingView startupLoadingView;
    private int recordingPreset;
    private int recordingPermissionResult;
    private Intent recordingPermissionData;
    private MediaProjection recordingProjection;
    private MediaRecorder recordingRecorder;
    private VirtualDisplay recordingDisplay;
    private ParcelFileDescriptor recordingDescriptor;
    private Uri recordingUri;
    private File recordingLegacyFile;
    private boolean recordingStopping;
    private WindowManager recordingControlsManager;
    private RecordingControlsView recordingControlsView;

    /** Lightweight Java overlay shown while Vulkan and game assets initialise.
     * It replaces the launcher-icon/black gap and remains above the native
     * surface until native code has submitted the first game frame. */
    private static final class StartupLoadingView extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final RectF arc = new RectF();
        private final float density;
        private Shader background;

        StartupLoadingView(Context context) {
            super(context);
            density = getResources().getDisplayMetrics().density;
            setClickable(true);
            setFocusable(true);
            setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        }

        @Override
        protected void onSizeChanged(int width, int height, int oldWidth, int oldHeight) {
            background = new LinearGradient(0, 0, width, height,
                    new int[] { 0xff071226, 0xff121c3b, 0xff28133f },
                    new float[] { 0f, 0.55f, 1f }, Shader.TileMode.CLAMP);
        }

        @Override
        protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            float width = getWidth();
            float height = getHeight();
            if (width <= 0 || height <= 0) return;

            paint.setStyle(Paint.Style.FILL);
            paint.setShader(background);
            canvas.drawRect(0, 0, width, height, paint);
            paint.setShader(null);

            float cx = width * 0.5f;
            float cy = height * 0.46f;
            float radius = Math.max(28f * density, Math.min(width, height) * 0.075f);
            float stroke = Math.max(3f * density, radius * 0.095f);

            /* Soft concentric accents give the otherwise empty ring some depth. */
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeCap(Paint.Cap.ROUND);
            paint.setStrokeWidth(stroke * 2.8f);
            paint.setColor(0x1423cce7);
            canvas.drawCircle(cx, cy, radius, paint);
            paint.setStrokeWidth(stroke);
            paint.setColor(0x384d6d8f);
            canvas.drawCircle(cx, cy, radius, paint);

            float turn = (SystemClock.uptimeMillis() % 1400L) * 360f / 1400f;
            arc.set(cx - radius, cy - radius, cx + radius, cy + radius);
            canvas.save();
            canvas.rotate(turn, cx, cy);
            paint.setStrokeWidth(stroke);
            paint.setColor(0xff70e6ff);
            canvas.drawArc(arc, -90f, 112f, false, paint);
            paint.setColor(0xffbd78ff);
            canvas.drawArc(arc, 49f, 46f, false, paint);
            canvas.restore();

            paint.setStyle(Paint.Style.FILL);
            paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
            paint.setTextAlign(Paint.Align.CENTER);
            paint.setLetterSpacing(0.08f);
            paint.setTextSize(Math.max(18f * density, radius * 0.42f));
            paint.setColor(0xfff5f8ff);
            canvas.drawText("CUBIC BATTLE 4", cx, cy + radius + 42f * density, paint);

            paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.NORMAL));
            paint.setLetterSpacing(0.18f);
            paint.setTextSize(Math.max(10f * density, radius * 0.22f));
            paint.setColor(0xff9cb2d5);
            String loading = "ru".equals(Locale.getDefault().getLanguage()) ? "ЗАГРУЗКА" : "LOADING";
            canvas.drawText(loading, cx, cy + radius + 64f * density, paint);

            postInvalidateOnAnimation();
        }
    }

    /** Player-only copy of the touch controls. It lives in its own secure
     * window: SurfaceFlinger shows it on the phone but MediaProjection omits
     * the layer, leaving the clean Vulkan game frame underneath in the video. */
    private static final class RecordingControlsView extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private float[] state = new float[0];
        private String[] labels = new String[0];

        RecordingControlsView(Context context) {
            super(context);
            setBackgroundColor(Color.TRANSPARENT);
            setLayerType(View.LAYER_TYPE_SOFTWARE, null);
        }

        void setControls(float[] next, String text) {
            state = next == null ? new float[0] : next.clone();
            labels = text == null ? new String[0] : text.split("\\n", -1);
            invalidate();
        }

        private float px(float x) { return state.length < 2 || state[0] <= 0 ? x : x * getWidth() / state[0]; }
        private float py(float y) { return state.length < 2 || state[1] <= 0 ? y : y * getHeight() / state[1]; }
        private float pr(float r) {
            if (state.length < 2 || state[0] <= 0 || state[1] <= 0) return r;
            return r * Math.min(getWidth() / state[0], getHeight() / state[1]);
        }

        private void drawPad(Canvas canvas, int slot, int labelSlot) {
            int base = 7 + slot * 4;
            if (base + 3 >= state.length || state[base + 2] <= 0) return;
            float x = px(state[base]);
            float y = py(state[base + 1]);
            float r = pr(state[base + 2]);
            int rgb = ((int)state[base + 3]) & 0x00ffffff;
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(0xff000000 | rgb);
            canvas.drawCircle(x, y, r, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(Math.max(2f, pr(2)));
            paint.setColor(Color.BLACK);
            canvas.drawCircle(x, y, r, paint);
            if (labelSlot >= labels.length || labels[labelSlot].length() == 0) return;
            String label = labels[labelSlot];
            paint.setStyle(Paint.Style.FILL);
            paint.setTypeface(Typeface.create(Typeface.DEFAULT, Typeface.BOLD));
            paint.setTextAlign(Paint.Align.CENTER);
            float size = r * 0.58f;
            paint.setTextSize(size);
            float max = r * 1.62f;
            if (paint.measureText(label) > max)
                paint.setTextSize(size * max / paint.measureText(label));
            paint.setColor(Color.WHITE);
            Paint.FontMetrics fm = paint.getFontMetrics();
            canvas.drawText(label, x, y - (fm.ascent + fm.descent) * 0.5f, paint);
        }

        @Override protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            if (state.length < 28) return;
            float jx = px(state[2]);
            float jy = py(state[3]);
            float jr = pr(state[4]);
            paint.setColor(Color.BLACK);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(Math.max(3f, pr(4)));
            canvas.drawCircle(jx, jy, jr, paint);
            paint.setStyle(Paint.Style.FILL);
            canvas.drawCircle(px(state[2] + state[5]), py(state[3] + state[6]), pr(34), paint);
            for (int slot = 0; slot < 5; slot++) drawPad(canvas, slot, slot);
        }
    }

    private EditText chatEditor;
    private boolean syncingFromNative;
    private boolean keyboardWasVisible;

    private volatile boolean wantKeyboard;

    private volatile boolean editorActive;

    private volatile boolean imeLooksVisible;
    private int showAttempts;

    private native void nativeBackspaceKey(int action);
    private native void nativeReplaceText(String text);
    private native void nativeSubmitText();
    private native void nativeKeyboardHidden();
    private native void nativeRecordingState(int state);

    private void replaceTextNative(String text) {
        if (nativeReady) try { nativeReplaceText(text); } catch (UnsatisfiedLinkError ignored) { }
    }
    private void submitTextNative() {
        if (nativeReady) try { nativeSubmitText(); } catch (UnsatisfiedLinkError ignored) { }
    }
    private void keyboardHiddenNative() {
        if (nativeReady) try { nativeKeyboardHidden(); } catch (UnsatisfiedLinkError ignored) { }
    }
    private void recordingStateNative(int state) {
        if (nativeReady) try { nativeRecordingState(state); } catch (UnsatisfiedLinkError ignored) { }
    }

    private static final int REQUEST_PICK_ZIP = 4203;
    private static final int REQUEST_SAVE_ZIP = 4204;

    private native void nativePickedFd(int fd);
    private native void nativeSavedFd(int fd);

    private void handFdNative(int fd, boolean saving) {
        if (!nativeReady) {
            closeQuietly(fd);
            return;
        }
        try {
            if (saving) nativeSavedFd(fd); else nativePickedFd(fd);
        } catch (UnsatisfiedLinkError ignored) {
            closeQuietly(fd);
        }
    }

    private static void closeQuietly(int fd) {
        try {
            ParcelFileDescriptor.adoptFd(fd).close();
        } catch (Exception ignored) {
            // Nothing to release.
        }
    }

    /** System file manager: choose a mod .zip to import. */
    public void pickModZip() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                    intent.addCategory(Intent.CATEGORY_OPENABLE);
                    intent.setType("*/*");
                    startActivityForResult(intent, REQUEST_PICK_ZIP);
                } catch (RuntimeException ignored) {
                    // No document picker on this device; the game falls back to its own browser.
                }
            }
        });
    }

    /** System file manager: choose where to save the exported .zip. */
    public void saveModZip(final String name) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                    intent.addCategory(Intent.CATEGORY_OPENABLE);
                    intent.setType("application/octet-stream");
                    intent.putExtra(Intent.EXTRA_TITLE, name == null ? "mod.zip" : name);
                    startActivityForResult(intent, REQUEST_SAVE_ZIP);
                } catch (RuntimeException ignored) {
                    // Same fallback as above.
                }
            }
        });
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == REQUEST_SCREEN_CAPTURE) {
            if (resultCode == RESULT_OK && data != null) {
                recordingPermissionResult = resultCode;
                recordingPermissionData = data;
                recordingStateNative(1); /* permission ready: game starts 3-2-1 */
            } else {
                recordingPermissionData = null;
                recordingStateNative(-1);
            }
            enterImmersiveMode();
            return;
        }
        if (resultCode != RESULT_OK || data == null || data.getData() == null)
            return;
        if (requestCode != REQUEST_PICK_ZIP && requestCode != REQUEST_SAVE_ZIP)
            return;
        boolean saving = requestCode == REQUEST_SAVE_ZIP;
        try {
            ParcelFileDescriptor descriptor =
                    getContentResolver().openFileDescriptor(data.getData(), saving ? "w" : "r");
            if (descriptor == null)
                return;
            handFdNative(descriptor.detachFd(), saving);
        } catch (Exception ignored) {
            // The document could not be opened; the game shows its own message.
        }
    }

    /** Ask Android for one MediaProjection session. The game waits for the
     * result and owns the visible 3-2-1 countdown before startGameRecording. */
    public void prepareGameRecording(final int preset) {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                stopRecordingInternal(false);
                recordingPreset = Math.max(0, Math.min(2, preset));
                MediaProjectionManager manager = (MediaProjectionManager)
                        getSystemService(Context.MEDIA_PROJECTION_SERVICE);
                if (manager == null) {
                    recordingStateNative(-1);
                    return;
                }
                try {
                    startActivityForResult(manager.createScreenCaptureIntent(), REQUEST_SCREEN_CAPTURE);
                } catch (RuntimeException error) {
                    recordingStateNative(-1);
                }
            }
        });
    }

    /** Called by native code after its countdown reaches zero. */
    public void startGameRecording() {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                if (recordingPermissionData == null) {
                    recordingStateNative(-1);
                    return;
                }
                try {
                    RecordingService.begin(GameActivity.this);
                } catch (RuntimeException error) {
                    recordingStateNative(-1);
                }
            }
        });
    }

    /** The foreground service calls this only after Android has accepted its
     * mediaProjection service type. */
    static void recordingServiceReady() {
        final GameActivity activity = activeInstance;
        if (activity == null) return;
        activity.runOnUiThread(new Runnable() {
            @Override public void run() { activity.startRecorderAfterForeground(); }
        });
    }

    static void stopRecordingFromService() {
        final GameActivity activity = activeInstance;
        if (activity == null) return;
        activity.runOnUiThread(new Runnable() {
            @Override public void run() { activity.stopRecordingInternal(true); }
        });
    }

    @SuppressWarnings("deprecation")
    private void startRecorderAfterForeground() {
        if (recordingPermissionData == null) {
            RecordingService.finish(this);
            recordingStateNative(-1);
            return;
        }
        if (recordingRecorder != null) return;
        int width = 1280;
        int height = 720;
        int bitrate = 8000000;
        if (recordingPreset == 1) {
            width = 1080;
            height = 1920;
            bitrate = 10000000;
        } else if (recordingPreset == 2) {
            width = 1920;
            height = 1080;
            bitrate = 12000000;
        }
        try {
            MediaProjectionManager manager = (MediaProjectionManager)
                    getSystemService(Context.MEDIA_PROJECTION_SERVICE);
            if (manager == null) throw new IOException("MediaProjection unavailable");
            recordingProjection = manager.getMediaProjection(
                    recordingPermissionResult, recordingPermissionData);
            recordingPermissionData = null; /* Android 14 permits one session per consent. */
            if (recordingProjection == null) throw new IOException("MediaProjection denied");

            recordingRecorder = Build.VERSION.SDK_INT >= 31
                    ? new MediaRecorder(this) : new MediaRecorder();
            recordingRecorder.setVideoSource(MediaRecorder.VideoSource.SURFACE);
            recordingRecorder.setOutputFormat(MediaRecorder.OutputFormat.MPEG_4);
            recordingRecorder.setVideoEncoder(MediaRecorder.VideoEncoder.H264);
            recordingRecorder.setVideoSize(width, height);
            recordingRecorder.setVideoFrameRate(30);
            recordingRecorder.setVideoEncodingBitRate(bitrate);
            prepareRecordingOutput(recordingRecorder);
            recordingRecorder.prepare();

            recordingProjection.registerCallback(new MediaProjection.Callback() {
                @Override public void onStop() {
                    if (!recordingStopping) stopRecordingInternal(true);
                }
            }, new Handler(Looper.getMainLooper()));
            recordingDisplay = recordingProjection.createVirtualDisplay(
                    "Cubic Battle 4 recording", width, height,
                    getResources().getDisplayMetrics().densityDpi,
                    DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR,
                    recordingRecorder.getSurface(), null, null);
            recordingRecorder.start();
            recordingStateNative(2);
        } catch (Exception error) {
            stopRecordingInternal(false);
            recordingStateNative(-1);
        }
    }

    private void prepareRecordingOutput(MediaRecorder recorder) throws IOException {
        String stamp = new SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(new Date());
        String name = "CubicBattle4_" + stamp + ".mp4";
        if (Build.VERSION.SDK_INT >= 29) {
            ContentValues values = new ContentValues();
            values.put(MediaStore.Video.Media.DISPLAY_NAME, name);
            values.put(MediaStore.Video.Media.MIME_TYPE, "video/mp4");
            values.put(MediaStore.Video.Media.RELATIVE_PATH,
                    Environment.DIRECTORY_MOVIES + "/CubicBattle4");
            values.put(MediaStore.Video.Media.IS_PENDING, 1);
            recordingUri = getContentResolver().insert(
                    MediaStore.Video.Media.EXTERNAL_CONTENT_URI, values);
            if (recordingUri == null) throw new IOException("Cannot create video");
            recordingDescriptor = getContentResolver().openFileDescriptor(recordingUri, "w");
            if (recordingDescriptor == null) throw new IOException("Cannot open video");
            recorder.setOutputFile(recordingDescriptor.getFileDescriptor());
            return;
        }
        File root = getExternalFilesDir(Environment.DIRECTORY_MOVIES);
        if (root == null) root = getFilesDir();
        File folder = new File(root, "CubicBattle4");
        if (!folder.exists() && !folder.mkdirs()) throw new IOException("Cannot create video folder");
        recordingLegacyFile = new File(folder, name);
        recorder.setOutputFile(recordingLegacyFile.getAbsolutePath());
    }

    /** Native Back and the notification both use this stop path. */
    public void stopGameRecording() {
        runOnUiThread(new Runnable() {
            @Override public void run() { stopRecordingInternal(true); }
        });
    }

    /** Update (or remove) the secure player-only controls. The float layout is
     * screen size, joystick x/y/r/offset, then five x/y/r/rgb pad records. */
    public void showRecordingControls(final float[] state, final String labels) {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                if (state == null || state.length < 28) {
                    hideRecordingControlsInternal();
                    return;
                }
                if (recordingControlsView == null) {
                    recordingControlsManager = (WindowManager)getSystemService(WINDOW_SERVICE);
                    if (recordingControlsManager == null) return;
                    recordingControlsView = new RecordingControlsView(GameActivity.this);
                    recordingControlsView.setSystemUiVisibility(
                            View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                                    | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
                    WindowManager.LayoutParams params = new WindowManager.LayoutParams(
                            WindowManager.LayoutParams.MATCH_PARENT,
                            WindowManager.LayoutParams.MATCH_PARENT,
                            WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                                    | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                                    | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN
                                    | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS
                                    | WindowManager.LayoutParams.FLAG_SECURE,
                            PixelFormat.TRANSLUCENT);
                    params.gravity = Gravity.TOP | Gravity.START;
                    params.token = getWindow().getDecorView().getWindowToken();
                    params.setTitle("Cubic Battle 4 player controls");
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
                        params.layoutInDisplayCutoutMode =
                                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
                    }
                    try {
                        recordingControlsManager.addView(recordingControlsView, params);
                    } catch (RuntimeException error) {
                        recordingControlsView = null;
                        recordingControlsManager = null;
                        return;
                    }
                }
                recordingControlsView.setControls(state, labels);
            }
        });
    }

    private void hideRecordingControlsInternal() {
        if (recordingControlsView != null && recordingControlsManager != null) {
            try { recordingControlsManager.removeViewImmediate(recordingControlsView); }
            catch (RuntimeException ignored) { }
        }
        recordingControlsView = null;
        recordingControlsManager = null;
    }

    private void stopRecordingInternal(boolean save) {
        hideRecordingControlsInternal();
        if (recordingStopping) return;
        if (recordingRecorder == null && recordingProjection == null
                && recordingDescriptor == null && recordingUri == null) {
            if (!save) recordingPermissionData = null;
            return;
        }
        recordingStopping = true;
        boolean kept = save;
        if (recordingRecorder != null) {
            try {
                if (save) recordingRecorder.stop();
            } catch (RuntimeException error) {
                kept = false;
            }
            try { recordingRecorder.reset(); } catch (RuntimeException ignored) { }
            recordingRecorder.release();
            recordingRecorder = null;
        }
        if (recordingDisplay != null) {
            recordingDisplay.release();
            recordingDisplay = null;
        }
        MediaProjection projection = recordingProjection;
        recordingProjection = null;
        if (projection != null) {
            try { projection.stop(); } catch (RuntimeException ignored) { }
        }
        if (recordingDescriptor != null) {
            try { recordingDescriptor.close(); } catch (IOException ignored) { }
            recordingDescriptor = null;
        }
        if (recordingUri != null) {
            if (Build.VERSION.SDK_INT >= 29 && kept) {
                ContentValues ready = new ContentValues();
                ready.put(MediaStore.Video.Media.IS_PENDING, 0);
                getContentResolver().update(recordingUri, ready, null, null);
            } else if (!kept) {
                getContentResolver().delete(recordingUri, null, null);
            }
            recordingUri = null;
        }
        if (recordingLegacyFile != null && !kept) recordingLegacyFile.delete();
        recordingLegacyFile = null;
        recordingPermissionData = null;
        recordingStopping = false;
        recordingStateNative(kept ? 0 : -1);
        RecordingService.finish(this);
        if (kept) Toast.makeText(this, "Video saved to Movies/CubicBattle4", Toast.LENGTH_LONG).show();
    }

    /** Android 13+ asks for notification permission at runtime; older versions grant it. */
    private void requestNotificationPermission() {
        if (Build.VERSION.SDK_INT >= 33
                && checkSelfPermission(POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[] { POST_NOTIFICATIONS }, REQUEST_NOTIFICATIONS);
        }
    }

    /* Render through a front-camera cutout instead of shrinking the game to a
     * safe area.  In landscape, shortEdges covers the physical camera side. */
    private void allowDisplayCutout() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams params = getWindow().getAttributes();
            params.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(params);
        }
    }

    @SuppressWarnings("deprecation")
    private void enterImmersiveMode() {
        getWindow().getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                        | View.SYSTEM_UI_FLAG_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                        | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                        | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    private void showStartupLoading() {
        if (startupLoadingView != null) return;
        startupLoadingView = new StartupLoadingView(this);
        FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.MATCH_PARENT);
        addContentView(startupLoadingView, params);
        startupLoadingView.bringToFront();
    }

    /** Called from the native loop after its first game frame is submitted. */
    public void hideStartupLoading() {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                final StartupLoadingView loading = startupLoadingView;
                if (loading == null) return;
                loading.animate().cancel();
                loading.animate().alpha(0f).setDuration(220L).withEndAction(new Runnable() {
                    @Override public void run() {
                        loading.setVisibility(View.GONE);
                        if (startupLoadingView == loading) startupLoadingView = null;
                    }
                }).start();
            }
        });
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        activeInstance = this;
        getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
        allowDisplayCutout();
        enterImmersiveMode();
        showStartupLoading();

        requestNotificationPermission();
        try {
            PresenceJobService.schedule(this);
        } catch (RuntimeException ignored) {
            // The background call is optional; the game must start regardless.
        }

        chatEditor = new EditText(this);
        chatEditor.setSingleLine(true);

        chatEditor.setTextColor(Color.TRANSPARENT);
        chatEditor.setHintTextColor(Color.TRANSPARENT);
        chatEditor.setBackgroundColor(Color.TRANSPARENT);
        chatEditor.setCursorVisible(false);
        chatEditor.setAlpha(1f);
        chatEditor.setGravity(Gravity.TOP | Gravity.START);
        chatEditor.setFocusable(true);
        chatEditor.setFocusableInTouchMode(true);
        chatEditor.setClickable(false);
        chatEditor.setLongClickable(false);

        chatEditor.setOnTouchListener(new View.OnTouchListener() {
            @Override
            public boolean onTouch(View view, android.view.MotionEvent event) {
                if (event.getAction() == android.view.MotionEvent.ACTION_DOWN) {
                    hideGameKeyboard();
                }
                return true;
            }
        });

        chatEditor.setInputType(InputType.TYPE_CLASS_TEXT
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
                | InputType.TYPE_TEXT_VARIATION_FILTER);
        chatEditor.setImeOptions(EditorInfo.IME_ACTION_DONE
                | EditorInfo.IME_FLAG_NO_EXTRACT_UI
                | EditorInfo.IME_FLAG_NO_FULLSCREEN);
        chatEditor.setFilters(new InputFilter[] { new InputFilter.LengthFilter(95) });
        chatEditor.setVisibility(View.INVISIBLE);

        float density = getResources().getDisplayMetrics().density;
        int editorH = Math.max(48, (int) (48f * density));
        FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, editorH, Gravity.TOP);
        addContentView(chatEditor, params);

        /* IMEs that delete through InputConnection are handled by EditText's
         * own repeat. IMEs / hardware keys that send KeyEvents go to the C
         * timer below, and are consumed here so EditText does not double-delete. */
        chatEditor.setOnKeyListener(new View.OnKeyListener() {
            @Override public boolean onKey(View view, int keyCode, KeyEvent event) {
                if (!nativeReady || !wantKeyboard) return false;
                if (keyCode != KeyEvent.KEYCODE_DEL && keyCode != KeyEvent.KEYCODE_FORWARD_DEL) return false;
                int action = event.getAction();
                if (action == KeyEvent.ACTION_DOWN || action == KeyEvent.ACTION_UP) {
                    try { nativeBackspaceKey(action); } catch (UnsatisfiedLinkError ignored) { return false; }
                    return true;
                }
                return false;
            }
        });
        chatEditor.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) { }
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) { }
            @Override public void afterTextChanged(Editable value) {
                if (syncingFromNative) return;
                replaceTextNative(value.toString());
            }
        });
        chatEditor.setOnFocusChangeListener(new View.OnFocusChangeListener() {
            @Override
            public void onFocusChange(View view, boolean focused) {
                if (focused) {
                    editorActive = nativeReady && wantKeyboard
                            && chatEditor.getVisibility() == View.VISIBLE;
                    return;
                }

                if (wantKeyboard && chatEditor.getVisibility() == View.VISIBLE) {
                    chatEditor.post(new Runnable() {
                        @Override public void run() { claimEditorFocus(); }
                    });
                } else {
                    editorActive = false;
                }
            }
        });
        chatEditor.setOnEditorActionListener(new TextView.OnEditorActionListener() {
            @Override
            public boolean onEditorAction(TextView view, int actionId, KeyEvent event) {
                boolean enter = actionId == EditorInfo.IME_ACTION_SEND
                        || actionId == EditorInfo.IME_ACTION_DONE
                        || (event != null && event.getKeyCode() == KeyEvent.KEYCODE_ENTER
                            && event.getAction() == KeyEvent.ACTION_DOWN);
                if (enter) {
                    submitTextNative();
                    return true;
                }
                return false;
            }
        });

        chatEditor.getRootView().getViewTreeObserver().addOnGlobalLayoutListener(
                new ViewTreeObserver.OnGlobalLayoutListener() {
                    @Override
                    public void onGlobalLayout() {
                        View root = chatEditor.getRootView();
                        Rect visible = new Rect();
                        root.getWindowVisibleDisplayFrame(visible);
                        boolean keyboardVisible = root.getHeight() - visible.bottom
                                > root.getHeight() * 0.15f;
                        imeLooksVisible = keyboardVisible;
                        if (wantKeyboard) claimEditorFocus();
                        if (keyboardVisible) {
                            keyboardWasVisible = true;
                        } else if (keyboardWasVisible) {
                            keyboardWasVisible = false;
                            keyboardHiddenNative();
                        }
                    }
                });
        /* addContentView(chatEditor) runs after the loader was created. Keep the
         * loader as the topmost view until native rendering explicitly hides it. */
        if (startupLoadingView != null) startupLoadingView.bringToFront();
    }

    /** Post exit notification immediately without queuing on UI thread. */
    public void showByeNotice(final String text) {
        try {
            GameNotifier.postBye(getApplicationContext(), text);
        } catch (RuntimeException ignored) {
            // The goodbye is optional; the game must never be blocked on exit.
        }
    }

    private void claimEditorFocus() {
        if (chatEditor == null || !wantKeyboard) return;
        if (chatEditor.getVisibility() != View.VISIBLE) chatEditor.setVisibility(View.VISIBLE);
        if (!chatEditor.hasFocus()) chatEditor.requestFocus();
        editorActive = nativeReady;
    }

    public void showGameKeyboard(final String currentText) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (chatEditor == null) return;
                wantKeyboard = true;
                chatEditor.setVisibility(View.VISIBLE);
                chatEditor.bringToFront();
                replaceEditorText(currentText);
                claimEditorFocus();
                getWindow().setSoftInputMode(
                        WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE
                                | WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
                if (imeLooksVisible) {

                    claimEditorFocus();
                    return;
                }
                showAttempts = 0;
                requestShowWhenReady();
            }
        });
    }

    private void requestShowWhenReady() {
        if (chatEditor == null) return;
        final int attempt = showAttempts++;
        if (attempt >= 10) return;
        chatEditor.postDelayed(new Runnable() {
            @Override
            public void run() {
                if (chatEditor == null || !wantKeyboard || imeLooksVisible) return;
                claimEditorFocus();
                InputMethodManager input = (InputMethodManager)
                        getSystemService(Context.INPUT_METHOD_SERVICE);
                if (input != null) {
                    if (!input.isActive(chatEditor)) chatEditor.requestFocus();
                    input.showSoftInput(chatEditor, InputMethodManager.SHOW_FORCED);
                }
                requestShowWhenReady();
            }
        }, attempt == 0 ? 60 : 120);
    }

    public void setGameKeyboardText(final String text) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                replaceEditorText(text);
                if (wantKeyboard) claimEditorFocus();
            }
        });
    }

    public boolean gameKeyboardActive() {
        return wantKeyboard;
    }

    /** Local wall clock in milliseconds, used by the in-game New Year countdown. */
    public long gameWallClockMillis() {
        return System.currentTimeMillis();
    }

    public void hideGameKeyboard() {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (chatEditor == null) return;
                wantKeyboard = false;
                InputMethodManager input = (InputMethodManager)
                        getSystemService(Context.INPUT_METHOD_SERVICE);
                if (input != null) {
                    input.hideSoftInputFromWindow(chatEditor.getWindowToken(), 0);
                }
                editorActive = false;
                imeLooksVisible = false;
                showAttempts = 10;
                getWindow().setSoftInputMode(
                        WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
                chatEditor.clearFocus();
                chatEditor.setVisibility(View.INVISIBLE);

                keyboardHiddenNative();
            }
        });
    }

    private void replaceEditorText(String text) {
        if (chatEditor == null) return;
        String safe = text == null ? "" : text;
        if (safe.contentEquals(chatEditor.getText())) return;
        boolean shrinking = safe.length() < chatEditor.length();
        syncingFromNative = true;
        chatEditor.setText(safe);
        chatEditor.setSelection(chatEditor.length());
        syncingFromNative = false;

        if (shrinking) {
            InputMethodManager input = (InputMethodManager)
                    getSystemService(Context.INPUT_METHOD_SERVICE);
            if (input != null) input.restartInput(chatEditor);
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);

        if (hasFocus) {
            allowDisplayCutout();
            enterImmersiveMode();
        }
        if (hasFocus && wantKeyboard && chatEditor != null) {
            claimEditorFocus();
            if (!imeLooksVisible) {
                showAttempts = 0;
                requestShowWhenReady();
            }
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        allowDisplayCutout();
        enterImmersiveMode();
    }

    @Override
    protected void onPause() {
        hideGameKeyboard();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        stopRecordingInternal(true);
        if (activeInstance == this) activeInstance = null;
        super.onDestroy();
    }
}
