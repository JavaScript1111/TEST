package com.cb4;

import android.app.NativeActivity;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.media.MediaRecorder;
import android.net.Uri;
import android.opengl.EGL14;
import android.opengl.EGLConfig;
import android.opengl.EGLContext;
import android.opengl.EGLDisplay;
import android.opengl.EGLExt;
import android.opengl.EGLSurface;
import android.opengl.GLES20;
import android.opengl.GLUtils;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.provider.MediaStore;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.PixelCopy;
import android.view.Surface;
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
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.FloatBuffer;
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
    private static final long RECORDING_FRAME_NS = 1000000000L / 30L;

    private StartupLoadingView startupLoadingView;
    private int recordingPreset;
    private MediaRecorder recordingRecorder;
    private Surface recordingInputSurface;
    private Bitmap recordingFrame;
    private int recordingOutputWidth;
    private int recordingOutputHeight;
    private HandlerThread recordingFrameThread;
    private EGLDisplay recordingEglDisplay = EGL14.EGL_NO_DISPLAY;
    private EGLContext recordingEglContext = EGL14.EGL_NO_CONTEXT;
    private EGLSurface recordingEglSurface = EGL14.EGL_NO_SURFACE;
    private int recordingGlProgram;
    private int recordingGlTexture;
    private int recordingGlPosition;
    private int recordingGlTexCoord;
    private FloatBuffer recordingGlVertices;
    private boolean recordingTextureReady;
    private long recordingLastTimestampNs;
    private Handler recordingFrameHandler;
    private volatile boolean recordingCapturing;
    private long recordingNextFrameNs;
    private ParcelFileDescriptor recordingDescriptor;
    private Uri recordingUri;
    private File recordingLegacyFile;
    private volatile boolean recordingStopping;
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

    /** Player-only copy of the touch controls. It lives in a separate secure
     * layer: the player sees the normal controls while PixelCopy records only
     * the clean game window underneath. */
    private static final class RecordingControlsView extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Typeface normalTypeface;
        private final Typeface winterTypeface;
        private float[] state = new float[0];
        private String[] labels = new String[0];

        RecordingControlsView(Context context) {
            super(context);
            setBackgroundColor(Color.TRANSPARENT);
            setLayerType(View.LAYER_TYPE_SOFTWARE, null);
            Typeface normal;
            Typeface winter;
            try {
                normal = Typeface.createFromAsset(context.getAssets(), "fonts/ComicRelief-Regular.ttf");
            } catch (RuntimeException error) {
                normal = Typeface.create(Typeface.DEFAULT, Typeface.NORMAL);
            }
            try {
                winter = Typeface.createFromAsset(context.getAssets(), "fonts/SorbonneZirkular.ttf");
            } catch (RuntimeException error) {
                winter = normal;
            }
            normalTypeface = normal;
            winterTypeface = winter;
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
        private int controlAlpha() {
            if (state.length < 35) return 255;
            return Math.max(0, Math.min(255, Math.round(state[27] * 255f)));
        }

        private void drawPad(Canvas canvas, int slot, int labelSlot) {
            int base = 7 + slot * 4;
            if (base + 3 >= state.length || state[base + 2] <= 0) return;
            float x = px(state[base]);
            float y = py(state[base + 1]);
            float r = pr(state[base + 2]);
            int rgb = ((int)state[base + 3]) & 0x00ffffff;
            int alpha = controlAlpha();
            paint.setStyle(Paint.Style.FILL);
            paint.setColor((alpha << 24) | rgb);
            canvas.drawCircle(x, y, r, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(Math.max(2f, pr(2)));
            paint.setColor(alpha << 24);
            canvas.drawCircle(x, y, r, paint);
            if (labelSlot >= labels.length || labels[labelSlot].length() == 0) return;
            String label = labels[labelSlot];
            paint.setStyle(Paint.Style.FILL);
            paint.setTypeface(state[28] > 0.5f ? winterTypeface : normalTypeface);
            paint.setTextAlign(Paint.Align.CENTER);
            paint.setTextSize(pr(32f * state[29 + labelSlot]));
            paint.setColor((alpha << 24) | 0x00ffffff);
            Paint.FontMetrics fm = paint.getFontMetrics();
            canvas.drawText(label, x, y - (fm.ascent + fm.descent) * 0.5f, paint);
        }

        @Override protected void onDraw(Canvas canvas) {
            super.onDraw(canvas);
            if (state.length < 35) return;
            float jx = px(state[2]);
            float jy = py(state[3]);
            float jr = pr(state[4]);
            paint.setColor(controlAlpha() << 24);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(Math.max(1f, pr(4f * state[34])));
            canvas.drawCircle(jx, jy, jr, paint);
            paint.setStyle(Paint.Style.FILL);
            canvas.drawCircle(px(state[2] + state[5]), py(state[3] + state[6]), pr(34f * state[34]), paint);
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

    /** Prepare the in-game recorder without Android's screen-capture prompt.
     * The game owns both the clean source frame and the resulting MP4. */
    public void prepareGameRecording(final int preset) {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                if (recordingRecorder != null || recordingCapturing || recordingStopping) {
                    recordingStateNative(-1);
                    return;
                }
                recordingPreset = Math.max(0, Math.min(2, preset));
                recordingStateNative(1); /* ready: the game now runs its 3-2-1 */
            }
        });
    }

    /** Called by native code after its countdown reaches zero. */
    public void startGameRecording() {
        runOnUiThread(new Runnable() {
            @Override public void run() { startInternalRecorder(); }
        });
    }

    @SuppressWarnings("deprecation")
    private void startInternalRecorder() {
        if (recordingRecorder != null || recordingCapturing || recordingStopping) return;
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
            recordingInputSurface = recordingRecorder.getSurface();
            recordingOutputWidth = width;
            recordingOutputHeight = height;
            View source = getWindow().getDecorView();
            int sourceWidth = source.getWidth();
            int sourceHeight = source.getHeight();
            if (sourceWidth <= 0 || sourceHeight <= 0)
                throw new IOException("Game window is not ready");
            recordingFrame = Bitmap.createBitmap(sourceWidth, sourceHeight, Bitmap.Config.ARGB_8888);
            recordingFrameThread = new HandlerThread("CB4 game recorder");
            recordingFrameThread.start();
            recordingFrameHandler = new Handler(recordingFrameThread.getLooper());
            recordingRecorder.start();
            recordingFrameHandler.post(new Runnable() {
                @Override public void run() {
                    final boolean ready = initialiseRecordingEgl();
                    runOnUiThread(new Runnable() {
                        @Override public void run() {
                            if (!ready || recordingStopping) {
                                if (!recordingStopping) stopRecordingInternal(false);
                                return;
                            }
                            recordingNextFrameNs = System.nanoTime();
                            recordingCapturing = true;
                            recordingStateNative(2);
                            /* Let one native frame switch to the clean encoded
                             * layer before its first timestamped copy. */
                            getWindow().getDecorView().postDelayed(new Runnable() {
                                @Override public void run() { requestRecordingFrame(); }
                            }, 100L);
                        }
                    });
                }
            });
        } catch (Exception error) {
            stopRecordingInternal(false);
        }
    }

    /** PixelCopy reads this activity's own clean Vulkan window. The secure
     * player-control window is separate, so the player keeps the joystick and
     * buttons while they never enter the encoded frame. */
    private void requestRecordingFrame() {
        if (!recordingCapturing || recordingFrame == null) return;
        try {
            PixelCopy.request(getWindow(), recordingFrame, new PixelCopy.OnPixelCopyFinishedListener() {
                @Override public void onPixelCopyFinished(int result) {
                    if (!recordingCapturing) return;
                    if (result == PixelCopy.SUCCESS) {
                        if (!copyFrameToRecorder(System.nanoTime())) {
                            runOnUiThread(new Runnable() {
                                @Override public void run() { stopRecordingInternal(false); }
                            });
                            return;
                        }
                    }
                    scheduleRecordingFrame();
                }
            }, recordingFrameHandler);
        } catch (RuntimeException error) {
            stopRecordingInternal(false);
        }
    }

    private int compileRecordingShader(int type, String source) {
        int shader = GLES20.glCreateShader(type);
        if (shader == 0) return 0;
        GLES20.glShaderSource(shader, source);
        GLES20.glCompileShader(shader);
        int[] status = new int[1];
        GLES20.glGetShaderiv(shader, GLES20.GL_COMPILE_STATUS, status, 0);
        if (status[0] == 0) {
            GLES20.glDeleteShader(shader);
            return 0;
        }
        return shader;
    }

    /** Bind the MediaRecorder input surface to our own EGL producer. This is
     * an app surface, not a display mirror or Android screen-capture session. */
    private boolean initialiseRecordingEgl() {
        try {
            recordingEglDisplay = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY);
            if (recordingEglDisplay == EGL14.EGL_NO_DISPLAY) return false;
            if (!EGL14.eglInitialize(recordingEglDisplay, new int[2], 0, new int[2], 0)) return false;
            final int EGL_RECORDABLE_ANDROID = 0x3142;
            int[] configAttributes = {
                    EGL14.EGL_RED_SIZE, 8,
                    EGL14.EGL_GREEN_SIZE, 8,
                    EGL14.EGL_BLUE_SIZE, 8,
                    EGL14.EGL_RENDERABLE_TYPE, EGL14.EGL_OPENGL_ES2_BIT,
                    EGL14.EGL_SURFACE_TYPE, EGL14.EGL_WINDOW_BIT,
                    EGL_RECORDABLE_ANDROID, 1,
                    EGL14.EGL_NONE
            };
            EGLConfig[] configs = new EGLConfig[1];
            int[] count = new int[1];
            if (!EGL14.eglChooseConfig(recordingEglDisplay, configAttributes, 0,
                    configs, 0, configs.length, count, 0) || count[0] < 1) return false;
            int[] contextAttributes = {
                    EGL14.EGL_CONTEXT_CLIENT_VERSION, 2,
                    EGL14.EGL_NONE
            };
            recordingEglContext = EGL14.eglCreateContext(recordingEglDisplay, configs[0],
                    EGL14.EGL_NO_CONTEXT, contextAttributes, 0);
            if (recordingEglContext == null || recordingEglContext == EGL14.EGL_NO_CONTEXT) return false;
            recordingEglSurface = EGL14.eglCreateWindowSurface(recordingEglDisplay, configs[0],
                    recordingInputSurface, new int[] { EGL14.EGL_NONE }, 0);
            if (recordingEglSurface == null || recordingEglSurface == EGL14.EGL_NO_SURFACE) return false;
            if (!EGL14.eglMakeCurrent(recordingEglDisplay, recordingEglSurface,
                    recordingEglSurface, recordingEglContext)) return false;

            String vertexSource =
                    "attribute vec2 position; attribute vec2 textureCoordinate;" +
                    "varying vec2 texturePoint;" +
                    "void main(){gl_Position=vec4(position,0.0,1.0);texturePoint=textureCoordinate;}";
            String fragmentSource =
                    "precision mediump float; varying vec2 texturePoint; uniform sampler2D gameFrame;" +
                    "void main(){gl_FragColor=texture2D(gameFrame,texturePoint);}";
            int vertex = compileRecordingShader(GLES20.GL_VERTEX_SHADER, vertexSource);
            int fragment = compileRecordingShader(GLES20.GL_FRAGMENT_SHADER, fragmentSource);
            if (vertex == 0 || fragment == 0) {
                if (vertex != 0) GLES20.glDeleteShader(vertex);
                if (fragment != 0) GLES20.glDeleteShader(fragment);
                return false;
            }
            recordingGlProgram = GLES20.glCreateProgram();
            GLES20.glAttachShader(recordingGlProgram, vertex);
            GLES20.glAttachShader(recordingGlProgram, fragment);
            GLES20.glLinkProgram(recordingGlProgram);
            GLES20.glDeleteShader(vertex);
            GLES20.glDeleteShader(fragment);
            int[] linked = new int[1];
            GLES20.glGetProgramiv(recordingGlProgram, GLES20.GL_LINK_STATUS, linked, 0);
            if (linked[0] == 0) return false;
            recordingGlPosition = GLES20.glGetAttribLocation(recordingGlProgram, "position");
            recordingGlTexCoord = GLES20.glGetAttribLocation(recordingGlProgram, "textureCoordinate");
            int[] texture = new int[1];
            GLES20.glGenTextures(1, texture, 0);
            recordingGlTexture = texture[0];
            GLES20.glBindTexture(GLES20.GL_TEXTURE_2D, recordingGlTexture);
            GLES20.glTexParameteri(GLES20.GL_TEXTURE_2D, GLES20.GL_TEXTURE_MIN_FILTER, GLES20.GL_LINEAR);
            GLES20.glTexParameteri(GLES20.GL_TEXTURE_2D, GLES20.GL_TEXTURE_MAG_FILTER, GLES20.GL_LINEAR);
            GLES20.glTexParameteri(GLES20.GL_TEXTURE_2D, GLES20.GL_TEXTURE_WRAP_S, GLES20.GL_CLAMP_TO_EDGE);
            GLES20.glTexParameteri(GLES20.GL_TEXTURE_2D, GLES20.GL_TEXTURE_WRAP_T, GLES20.GL_CLAMP_TO_EDGE);
            float[] vertices = {
                    -1f, -1f, 0f, 1f,
                     1f, -1f, 1f, 1f,
                    -1f,  1f, 0f, 0f,
                     1f,  1f, 1f, 0f
            };
            recordingGlVertices = ByteBuffer.allocateDirect(vertices.length * 4)
                    .order(ByteOrder.nativeOrder()).asFloatBuffer();
            recordingGlVertices.put(vertices).position(0);
            recordingTextureReady = false;
            recordingLastTimestampNs = 0L;
            return GLES20.glGetError() == GLES20.GL_NO_ERROR;
        } catch (RuntimeException error) {
            return false;
        }
    }

    /** Upload one clean game frame and assign its actual monotonic capture
     * time to the encoder buffer. Gaps remain gaps, so slow frames can never
     * be compressed into the accelerated playback produced by burst capture. */
    private boolean copyFrameToRecorder(long timestampNs) {
        Bitmap frame = recordingFrame;
        if (frame == null || recordingEglDisplay == EGL14.EGL_NO_DISPLAY
                || recordingEglSurface == EGL14.EGL_NO_SURFACE || recordingGlProgram == 0) return false;
        try {
            GLES20.glViewport(0, 0, recordingOutputWidth, recordingOutputHeight);
            GLES20.glClearColor(0f, 0f, 0f, 1f);
            GLES20.glClear(GLES20.GL_COLOR_BUFFER_BIT);
            float scale = Math.min((float)recordingOutputWidth / frame.getWidth(),
                    (float)recordingOutputHeight / frame.getHeight());
            int drawWidth = Math.max(1, Math.round(frame.getWidth() * scale));
            int drawHeight = Math.max(1, Math.round(frame.getHeight() * scale));
            int left = (recordingOutputWidth - drawWidth) / 2;
            int bottom = (recordingOutputHeight - drawHeight) / 2;
            GLES20.glViewport(left, bottom, drawWidth, drawHeight);
            GLES20.glUseProgram(recordingGlProgram);
            GLES20.glActiveTexture(GLES20.GL_TEXTURE0);
            GLES20.glBindTexture(GLES20.GL_TEXTURE_2D, recordingGlTexture);
            if (recordingTextureReady) {
                GLUtils.texSubImage2D(GLES20.GL_TEXTURE_2D, 0, 0, 0, frame);
            } else {
                GLUtils.texImage2D(GLES20.GL_TEXTURE_2D, 0, frame, 0);
                recordingTextureReady = true;
            }
            int sampler = GLES20.glGetUniformLocation(recordingGlProgram, "gameFrame");
            GLES20.glUniform1i(sampler, 0);
            recordingGlVertices.position(0);
            GLES20.glEnableVertexAttribArray(recordingGlPosition);
            GLES20.glVertexAttribPointer(recordingGlPosition, 2, GLES20.GL_FLOAT,
                    false, 16, recordingGlVertices);
            recordingGlVertices.position(2);
            GLES20.glEnableVertexAttribArray(recordingGlTexCoord);
            GLES20.glVertexAttribPointer(recordingGlTexCoord, 2, GLES20.GL_FLOAT,
                    false, 16, recordingGlVertices);
            GLES20.glDrawArrays(GLES20.GL_TRIANGLE_STRIP, 0, 4);
            if (timestampNs <= recordingLastTimestampNs) timestampNs = recordingLastTimestampNs + 1L;
            EGLExt.eglPresentationTimeANDROID(recordingEglDisplay, recordingEglSurface, timestampNs);
            if (GLES20.glGetError() != GLES20.GL_NO_ERROR) return false;
            if (!EGL14.eglSwapBuffers(recordingEglDisplay, recordingEglSurface)) return false;
            recordingLastTimestampNs = timestampNs;
            return true;
        } catch (RuntimeException error) {
            return false;
        }
    }

    private void releaseRecordingEgl() {
        if (recordingEglDisplay != EGL14.EGL_NO_DISPLAY) {
            if (recordingEglContext != EGL14.EGL_NO_CONTEXT
                    && recordingEglSurface != EGL14.EGL_NO_SURFACE) {
                EGL14.eglMakeCurrent(recordingEglDisplay, recordingEglSurface,
                        recordingEglSurface, recordingEglContext);
                if (recordingGlTexture != 0)
                    GLES20.glDeleteTextures(1, new int[] { recordingGlTexture }, 0);
                if (recordingGlProgram != 0) GLES20.glDeleteProgram(recordingGlProgram);
            }
            EGL14.eglMakeCurrent(recordingEglDisplay, EGL14.EGL_NO_SURFACE,
                    EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT);
            if (recordingEglSurface != EGL14.EGL_NO_SURFACE)
                EGL14.eglDestroySurface(recordingEglDisplay, recordingEglSurface);
            if (recordingEglContext != EGL14.EGL_NO_CONTEXT)
                EGL14.eglDestroyContext(recordingEglDisplay, recordingEglContext);
            EGL14.eglReleaseThread();
            EGL14.eglTerminate(recordingEglDisplay);
        }
        recordingEglDisplay = EGL14.EGL_NO_DISPLAY;
        recordingEglContext = EGL14.EGL_NO_CONTEXT;
        recordingEglSurface = EGL14.EGL_NO_SURFACE;
        recordingGlProgram = 0;
        recordingGlTexture = 0;
        recordingGlVertices = null;
        recordingTextureReady = false;
        recordingLastTimestampNs = 0L;
    }

    /** Queue at wall-clock 30 fps. Slow frames are dropped rather than packed
     * together, preventing the accelerated playback produced by burst capture. */
    private void scheduleRecordingFrame() {
        if (!recordingCapturing) return;
        long now = System.nanoTime();
        recordingNextFrameNs += RECORDING_FRAME_NS;
        if (recordingNextFrameNs < now) recordingNextFrameNs = now + RECORDING_FRAME_NS;
        final long delayMs = Math.max(0L, (recordingNextFrameNs - now) / 1000000L);
        runOnUiThread(new Runnable() {
            @Override public void run() {
                if (!recordingCapturing) return;
                getWindow().getDecorView().postDelayed(new Runnable() {
                    @Override public void run() { requestRecordingFrame(); }
                }, delayMs);
            }
        });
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
                if (state == null || state.length < 35) {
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

    private void stopRecordingInternal(final boolean save) {
        if (recordingStopping) return;
        if (recordingRecorder == null && recordingDescriptor == null && recordingUri == null) return;
        recordingStopping = true;
        recordingCapturing = false;
        final HandlerThread frameThread = recordingFrameThread;
        final Handler frameHandler = recordingFrameHandler;
        Runnable finish = new Runnable() {
            @Override public void run() {
                boolean kept = save;
                releaseRecordingEgl();
                MediaRecorder recorder = recordingRecorder;
                recordingRecorder = null;
                if (recorder != null) {
                    try {
                        if (save) recorder.stop();
                    } catch (RuntimeException error) {
                        kept = false;
                    }
                    try { recorder.reset(); } catch (RuntimeException ignored) { }
                    try { recorder.release(); } catch (RuntimeException ignored) { }
                }
                Surface input = recordingInputSurface;
                recordingInputSurface = null;
                if (input != null) input.release();
                Bitmap frame = recordingFrame;
                recordingFrame = null;
                if (frame != null) frame.recycle();
                recordingFrameHandler = null;
                recordingFrameThread = null;
                if (frameThread != null) frameThread.quitSafely();
                final boolean outputKept = kept;
                runOnUiThread(new Runnable() {
                    @Override public void run() { finishRecordingOutput(outputKept); }
                });
            }
        };
        if (frameHandler != null) frameHandler.post(finish); else finish.run();
    }

    private void finishRecordingOutput(boolean kept) {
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
        recordingStopping = false;
        recordingStateNative(kept ? 0 : -1);
        /* Native controls are drawn again on the next game frame; keep the
         * secure copy for one beat so the player never sees them blink out. */
        getWindow().getDecorView().postDelayed(new Runnable() {
            @Override public void run() { hideRecordingControlsInternal(); }
        }, 50L);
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
        super.onDestroy();
    }
}
