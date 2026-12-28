package io.github.ariamokr.starship.view;

import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.graphics.Bitmap;
import android.media.MediaCodec;
import android.media.MediaCodecInfo;
import android.media.MediaFormat;
import android.media.MediaMuxer;
import android.net.Uri;
import android.os.Environment;
import android.os.ParcelFileDescriptor;
import android.provider.MediaStore;
import android.util.Log;
import android.view.Surface;

import java.io.IOException;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import java.util.PriorityQueue;

/** Photos and videos of what is shown, in the tablet's gallery (album "Starship") */
final class Films {
    private static final String TAG = "StarshipView";

    /**
     * A video that is being recorded: the pictures go to the surface, and the game's sound to sound (null: this one has none).
     * Each picture has its own time (System.nanoTime). The sound follows them a bit later: the network may be stuck for a moment
     */
    static final class Film {
        private static final int BLOCK = 1024; // frames: what the sound's encoder takes as one
        private static final long LATER = 2500000000L, FRAME = 1000000000L / FilmSound.RATE, LAST = 33333;
        final Surface surface;
        final int width, height;
        final String name;
        final FilmSound sound;
        private final ContentResolver resolver;
        private final Uri uri;
        private final ParcelFileDescriptor file;
        private final MediaCodec pictures;
        private MediaCodec sounds;
        private final MediaMuxer muxer;
        private final Thread writer;
        private volatile boolean ending, good;

        // For the writer only. Pictures wait until the sound is as far as they are, so that the file has both side by side. Times
        // are in microseconds
        private static final class Packet {
            final boolean ofSound;
            final ByteBuffer data;
            final MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();

            Packet(boolean ofSound, ByteBuffer from, MediaCodec.BufferInfo its) {
                this.ofSound = ofSound;
                data = ByteBuffer.allocate(its.size);
                data.put(from).flip();
                info.set(0, its.size, its.presentationTimeUs, its.flags);
            }
        }
        private final PriorityQueue<Packet> waiting =
            new PriorityQueue<>((a, b) -> Long.compare(a.info.presentationTimeUs, b.info.presentationTimeUs));
        private long soundUntil = Long.MIN_VALUE;
        private int pictureTrack = -1, soundTrack = -1;
        private boolean begun, soundFed, soundOver, full; // (full: nothing more can be written)
        private long first = Long.MIN_VALUE, last; // the pictures' times
        private long made, soundBehind;            // frames of the sound so far, and how much later its encoder brings them
        private final short[] block = new short[2 * BLOCK];

        /** turned: how far it has to be turned to the right when it's shown */
        Film(Context context, int width, int height, int turned, boolean withSound) throws IOException {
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
            MediaCodec encoder = null;
            MediaMuxer mux = null;
            try {
                encoder = pictureEncoder(width, height);
                surface = encoder.createInputSurface();
                mux = new MediaMuxer(file.getFileDescriptor(), MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4);
                mux.setOrientationHint(turned);
                encoder.start();
            } catch (IOException | RuntimeException e) { // (Android's own don't say much)
                if (encoder != null) {
                    encoder.release();
                }
                if (mux != null) {
                    mux.release();
                }
                file.close();
                resolver.delete(uri, null, null);
                throw new IOException(e);
            }
            pictures = encoder;
            muxer = mux;
            sounds = withSound ? soundEncoder() : null;
            sound = (sounds != null) ? new FilmSound() : null;
            writer = new Thread(this::write, "film writer");
            writer.start();
        }

        private static MediaCodec pictureEncoder(int width, int height) throws IOException {
            final MediaFormat format = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, width, height);
            format.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface);
            format.setInteger(MediaFormat.KEY_BIT_RATE, 16000000);
            format.setInteger(MediaFormat.KEY_FRAME_RATE, 30);
            format.setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 1);
            // (as Android's own recorder has it)
            format.setInteger(MediaFormat.KEY_COLOR_RANGE, MediaFormat.COLOR_RANGE_LIMITED);
            format.setInteger(MediaFormat.KEY_COLOR_STANDARD, MediaFormat.COLOR_STANDARD_BT601_PAL);
            format.setInteger(MediaFormat.KEY_COLOR_TRANSFER, MediaFormat.COLOR_TRANSFER_SDR_VIDEO);
            final MediaFormat better = new MediaFormat(format);
            better.setInteger(MediaFormat.KEY_PROFILE, MediaCodecInfo.CodecProfileLevel.AVCProfileHigh);
            better.setInteger(MediaFormat.KEY_LEVEL, MediaCodecInfo.CodecProfileLevel.AVCLevel5);
            for (MediaFormat one : new MediaFormat[] { better, format }) { // (not every device knows the better one)
                final MediaCodec encoder = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_AVC);
                try {
                    encoder.configure(one, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE);
                    return encoder;
                } catch (RuntimeException e) {
                    encoder.release();
                    if (one == format) {
                        throw e;
                    }
                }
            }
            throw new IllegalStateException();
        }

        /** null: then the video has no sound */
        private static MediaCodec soundEncoder() {
            MediaCodec encoder = null;
            try {
                encoder = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_AUDIO_AAC);
                final MediaFormat format = MediaFormat.createAudioFormat(MediaFormat.MIMETYPE_AUDIO_AAC, FilmSound.RATE, 2);
                format.setInteger(MediaFormat.KEY_AAC_PROFILE, MediaCodecInfo.CodecProfileLevel.AACObjectLC);
                format.setInteger(MediaFormat.KEY_BIT_RATE, 160000);
                format.setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, 4 * BLOCK);
                encoder.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE);
                encoder.start();
                return encoder;
            } catch (IOException | RuntimeException e) {
                Log.w(TAG, "no sound in the video", e);
                if (encoder != null) {
                    encoder.release();
                }
                return null;
            }
        }

        private void write() {
            boolean told = false, over = false;
            try {
                while (!over || ((sounds != null) && !soundOver)) {
                    if (ending && !told) {
                        told = true;
                        pictures.signalEndOfInputStream();
                    }
                    over |= over ? true : take(pictures, false, 10000);
                    if ((sounds != null) && ((first != Long.MIN_VALUE) || over)) {
                        try {
                            if (first == Long.MIN_VALUE) {
                                break; // (there wasn't a single picture)
                            }
                            feed(over);
                            soundOver |= take(sounds, true, over ? 10000 : 0);
                        } catch (IllegalStateException e) { // (the sound's encoder has given up: then without it from here on)
                            Log.w(TAG, "the video's sound has ended", e);
                            sounds.release();
                            sounds = null;
                        }
                    }
                    begin();
                }
            } catch (RuntimeException e) { // (its encoder has given up. Without it nobody waits any more until it takes a picture)
                Log.e(TAG, "the video has ended", e);
                pictures.release();
            }
            for (; begun && !waiting.isEmpty(); waiting.poll()) {
                keep(waiting.peek());
            }
            good = begun;
        }

        /** What this encoder has ready. True: that was all of it */
        private boolean take(MediaCodec encoder, boolean ofSound, long wait) {
            final MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
            for (;; wait = 0) {
                final int index = encoder.dequeueOutputBuffer(info, wait);
                if (index == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                    final MediaFormat format = encoder.getOutputFormat();
                    if (ofSound && !begun) {
                        // (it needs a while to get going: its first two packets are silent, and all of the sound comes so much
                        // later. That's taken off here, so no player has to know about it)
                        final String key = "encoder-delay";
                        soundBehind = format.getInteger(key, 2 * BLOCK) * 1000000L / FilmSound.RATE;
                        format.removeKey(key);
                        soundTrack = muxer.addTrack(format);
                    } else if (!ofSound && !begun) {
                        pictureTrack = muxer.addTrack(format);
                    }
                    continue;
                }
                if (index < 0) {
                    return false;
                }
                final ByteBuffer data = encoder.getOutputBuffer(index);
                if ((data != null) && (info.size > 0) && ((info.flags & MediaCodec.BUFFER_FLAG_CODEC_CONFIG) == 0)) {
                    data.position(info.offset).limit(info.offset + info.size);
                    if (!ofSound) {
                        first = (first == Long.MIN_VALUE) ? info.presentationTimeUs : first;
                        last = info.presentationTimeUs;
                    }
                    put(new Packet(ofSound, data, info));
                }
                encoder.releaseOutputBuffer(index, false);
                if ((info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) {
                    return true;
                }
            }
        }

        /** The sound's encoder gets what belongs to the pictures up to now. all: up to the last one, and that's the end */
        private void feed(boolean all) {
            // (never farther than the pictures: some cameras have a clock of their own)
            final long until = all ? last + LAST : Math.min(last, (System.nanoTime() - LATER) / 1000);
            while (!soundFed && (all || (first + (made + BLOCK) * 1000000L / FilmSound.RATE <= until))) {
                final int index = sounds.dequeueInputBuffer(0);
                if (index < 0) {
                    return;
                }
                final long begin = first + made * 1000000L / FilmSound.RATE;
                final int frames = (int) Math.max(0, Math.min(BLOCK, (until - begin) * FilmSound.RATE / 1000000L));
                final ByteBuffer to = sounds.getInputBuffer(index);
                to.clear();
                if (frames > 0) {
                    sound.take(first * 1000 + made * FRAME, block, frames);
                    to.order(ByteOrder.nativeOrder()).asShortBuffer().put(block, 0, 2 * frames);
                }
                soundFed = all && (frames < BLOCK);
                sounds.queueInputBuffer(index, 0, 4 * frames, begin, soundFed ? MediaCodec.BUFFER_FLAG_END_OF_STREAM : 0);
                made += frames;
            }
        }

        /** The file can begin when it's known what will be in it */
        private void begin() {
            if (begun || (pictureTrack < 0) || ((sounds != null) && (soundTrack < 0))) {
                return;
            }
            muxer.start();
            begun = true;
            put(null);
        }

        /** Everything goes into the file by its time. null: nothing new */
        private void put(Packet packet) {
            if (packet != null) {
                soundUntil = packet.ofSound ? packet.info.presentationTimeUs : soundUntil;
                waiting.add(packet);
            }
            while (begun && !waiting.isEmpty() && ((sounds == null) || (soundUntil >= waiting.peek().info.presentationTimeUs))) {
                keep(waiting.poll());
            }
        }

        private void keep(Packet packet) {
            final int track = packet.ofSound ? soundTrack : pictureTrack;
            packet.info.presentationTimeUs -= first + (packet.ofSound ? soundBehind : 0);
            if ((track < 0) || (packet.info.presentationTimeUs < 0) || full) {
                return;
            }
            try {
                muxer.writeSampleData(track, packet.data, packet.info);
            } catch (RuntimeException e) { // (what's there by now can be kept. The pictures are still taken: who draws them waits)
                Log.e(TAG, "no more of the video can be written", e);
                full = true;
            }
        }

        /** After nothing draws on the surface any more. False: there was nothing to keep */
        boolean stop() {
            boolean kept = false;
            try {
                if (sound != null) {
                    Thread.sleep(150); // (the last pictures' sound is still on its way)
                }
                ending = true;
                writer.join(8000);
                kept = !writer.isAlive() && good;
                if (kept) {
                    muxer.stop();
                }
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            } catch (RuntimeException e) {
                Log.e(TAG, "the video could not be ended", e);
                kept = false;
            }
            pictures.release();
            if (sounds != null) {
                sounds.release();
            }
            surface.release();
            try {
                writer.join(1000); // (if it was still at work, it notices now)
                muxer.release();
                file.close();
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            } catch (IOException | RuntimeException e) {
                Log.e(TAG, "the video could not be closed", e);
                kept = false;
            }
            if (kept) {
                finish(resolver, uri);
            } else {
                resolver.delete(uri, null, null);
            }
            return kept;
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
