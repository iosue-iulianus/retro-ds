package io.github.iosue_iulianus.retrods;

import android.content.Context;
import android.graphics.Rect;
import android.graphics.SurfaceTexture;
import android.media.MediaPlayer;
import android.util.Log;
import android.view.Gravity;
import android.view.Surface;
import android.view.TextureView;
import android.view.View;
import android.widget.FrameLayout;

/**
 * A saved clip playing in a place on a display (#170, a game's gallery): the
 * part of its picture asked for (the game's screen, not both screens
 * stacked), fitted in the room given and centred, looping, without sound.
 * Android's own player draws into a TextureView in a box that cuts it to
 * that part; the box goes over RetroDS's own picture on that display. All of
 * it on the UI thread.
 */
final class ClipPlayer implements TextureView.SurfaceTextureListener {
    private static final String TAG = "RetroDS";
    private final FrameLayout box;
    private final TextureView view;
    private final String path;
    private final int x, y, w, h;
    private final float cx, cy, cw, ch;
    private MediaPlayer player;
    private Surface surface;

    ClipPlayer(Context context, String path, int x, int y, int w, int h, float cx, float cy, float cw, float ch) {
        this.path = path;
        this.x = x;
        this.y = y;
        this.w = w;
        this.h = h;
        this.cx = cx;
        this.cy = cy;
        this.cw = Math.max(0.01f, cw);
        this.ch = Math.max(0.01f, ch);
        box = new FrameLayout(context);
        /* (shown from the start, the picture's view one pixel until the clip's size is known: a
         * hidden TextureView is never drawn, so its surface would never come and nothing would play) */
        view = new TextureView(context);
        view.setSurfaceTextureListener(this);
        box.addView(view, new FrameLayout.LayoutParams(1, 1));
    }

    /** The box, with where it goes on the display for now (the room given): the caller adds it. */
    View box() {
        return box;
    }

    FrameLayout.LayoutParams place() {
        FrameLayout.LayoutParams p = new FrameLayout.LayoutParams(Math.max(1, w), Math.max(1, h), Gravity.TOP | Gravity.LEFT);
        p.leftMargin = x;
        p.topMargin = y;
        return p;
    }

    /* the clip's size known: the box the part's shape, as large as fits the room, the whole picture behind it moved so that part shows */
    private void fit(int vw, int vh) {
        if (vw <= 0 || vh <= 0) return;
        float pw = vw * cw, ph = vh * ch;
        float k = Math.min(w / pw, h / ph);
        int bw = Math.max(1, Math.round(pw * k)), bh = Math.max(1, Math.round(ph * k));
        FrameLayout.LayoutParams bp = new FrameLayout.LayoutParams(bw, bh, Gravity.TOP | Gravity.LEFT);
        bp.leftMargin = x + (w - bw) / 2;
        bp.topMargin = y + (h - bh) / 2;
        box.setLayoutParams(bp);
        box.setClipBounds(new Rect(0, 0, bw, bh));
        box.setClipChildren(true);
        FrameLayout.LayoutParams vp = new FrameLayout.LayoutParams(Math.round(vw * k), Math.round(vh * k), Gravity.TOP | Gravity.LEFT);
        view.setLayoutParams(vp);
        view.setTranslationX(-cx * vw * k);
        view.setTranslationY(-cy * vh * k);
        Log.i(TAG, "clip: playing " + path + " (" + vw + "x" + vh + ", its part " + bw + "x" + bh + " at " + bp.leftMargin + "," + bp.topMargin + ")");
    }

    @Override
    public void onSurfaceTextureAvailable(SurfaceTexture st, int tw, int th) {
        try {
            surface = new Surface(st);
            player = new MediaPlayer();
            player.setDataSource(path);
            player.setSurface(surface);
            player.setLooping(true);
            player.setVolume(0, 0);
            player.setOnVideoSizeChangedListener((mp, vw, vh) -> fit(vw, vh));
            player.setOnPreparedListener(mp -> {
                fit(mp.getVideoWidth(), mp.getVideoHeight());
                mp.start();
            });
            player.setOnErrorListener((mp, what, extra) -> {
                Log.e(TAG, "clip: the player can't play " + path + " (" + what + ", " + extra + ")");
                return true;
            });
            player.prepareAsync();
        } catch (Exception e) {
            Log.e(TAG, "clip: can't open " + path + ": " + e);
        }
    }

    @Override
    public void onSurfaceTextureSizeChanged(SurfaceTexture st, int tw, int th) {
    }

    @Override
    public boolean onSurfaceTextureDestroyed(SurfaceTexture st) {
        release();
        return true;
    }

    @Override
    public void onSurfaceTextureUpdated(SurfaceTexture st) {
    }

    void release() {
        if (player != null) {
            try {
                player.release();
            } catch (Exception e) {
                Log.e(TAG, "clip: " + e);
            }
            player = null;
        }
        if (surface != null) {
            surface.release();
            surface = null;
        }
    }
}
