package io.github.ariamokr.starship.view;

import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.graphics.Bitmap;
import android.media.MediaRecorder;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.os.ParcelFileDescriptor;
import android.provider.MediaStore;
import android.view.Surface;

import java.io.IOException;
import java.io.OutputStream;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/** Photos and videos of what is shown, in the tablet's gallery (album "Starship") */
final class Films {
    /** A video that is being recorded: the pictures go to the surface */
    static final class Film {
        final Surface surface;
        final int width, height;
        final String name;
        private final ContentResolver resolver;
        private final Uri uri;
        private final ParcelFileDescriptor file;
        private final MediaRecorder recorder;

        Film(Context context, int width, int height) throws IOException {
            this.width = width;
            this.height = height;
            resolver = context.getContentResolver();
            name = name() + ".mp4";
            uri = insert(resolver, MediaStore.Video.Media.EXTERNAL_CONTENT_URI, name, "video/mp4",
                         Environment.DIRECTORY_MOVIES);
            file = resolver.openFileDescriptor(uri, "rw");
            if (file == null) {
                throw new IOException("no file for the video");
            }
            recorder = (Build.VERSION.SDK_INT >= 31) ? new MediaRecorder(context) : new MediaRecorder();
            try {
                recorder.setVideoSource(MediaRecorder.VideoSource.SURFACE);
                recorder.setOutputFormat(MediaRecorder.OutputFormat.MPEG_4);
                recorder.setVideoEncoder(MediaRecorder.VideoEncoder.H264);
                recorder.setVideoSize(width, height);
                recorder.setVideoFrameRate(30);
                recorder.setVideoEncodingBitRate(16000000);
                recorder.setOutputFile(file.getFileDescriptor());
                recorder.prepare();
                surface = recorder.getSurface();
                recorder.start();
            } catch (IOException | RuntimeException e) { // (Android's own only says "start failed")
                recorder.release();
                file.close();
                resolver.delete(uri, null, null);
                throw new IOException(e);
            }
        }

        /** After nothing draws on the surface any more. False: there was nothing to keep */
        boolean stop() {
            boolean good = true;
            try {
                recorder.stop();
            } catch (RuntimeException e) { // (stopped before the first picture)
                good = false;
            }
            recorder.release();
            surface.release();
            try {
                file.close();
            } catch (IOException e) {
                good = false;
            }
            if (good) {
                finish(resolver, uri);
            } else {
                resolver.delete(uri, null, null);
            }
            return good;
        }
    }

    private Films() {
    }

    /** The name that it has now */
    static String savePhoto(Context context, Bitmap picture) throws IOException {
        final ContentResolver resolver = context.getContentResolver();
        final String name = name() + ".jpg";
        final Uri uri = insert(resolver, MediaStore.Images.Media.EXTERNAL_CONTENT_URI, name, "image/jpeg",
                               Environment.DIRECTORY_PICTURES);
        try (OutputStream out = resolver.openOutputStream(uri)) {
            if ((out == null) || !picture.compress(Bitmap.CompressFormat.JPEG, 95, out)) {
                throw new IOException("the photo could not be written");
            }
        } catch (IOException e) {
            resolver.delete(uri, null, null);
            throw e;
        }
        finish(resolver, uri);
        return name;
    }

    private static String name() {
        return "starship-" + new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
    }

    private static Uri insert(ContentResolver resolver, Uri where, String name, String type, String folder)
        throws IOException {
        final ContentValues values = new ContentValues();
        values.put(MediaStore.MediaColumns.DISPLAY_NAME, name);
        values.put(MediaStore.MediaColumns.MIME_TYPE, type);
        values.put(MediaStore.MediaColumns.RELATIVE_PATH, folder + "/Starship");
        values.put(MediaStore.MediaColumns.IS_PENDING, 1); // (the gallery shows it when it's complete)
        final Uri uri = resolver.insert(where, values);
        if (uri == null) {
            throw new IOException("the gallery takes no file");
        }
        return uri;
    }

    private static void finish(ContentResolver resolver, Uri uri) {
        final ContentValues values = new ContentValues();
        values.put(MediaStore.MediaColumns.IS_PENDING, 0);
        resolver.update(uri, values, null, null);
    }
}
