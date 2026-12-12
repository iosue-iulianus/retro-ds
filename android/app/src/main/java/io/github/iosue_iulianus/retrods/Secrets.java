package io.github.iosue_iulianus.retrods;

import android.content.Context;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.security.KeyStore;
import java.util.Arrays;

import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;

/**
 * The player's secrets (src/secret.h, #90): RetroAchievements' sign-in token
 * and SteamGridDB's API key. Each is encrypted with AES-GCM under a key that
 * Android's Keystore makes and keeps (it never leaves the Keystore), and kept
 * in the app's own no-backup folder: no other app can read it, it isn't
 * backed up, and a copy taken off the device can't be decrypted. Nothing
 * secret is logged.
 */
final class Secrets {
    private static final String TAG = "RetroDS";
    private static final String ALIAS = "retrods-secrets";
    private static final int TAG_BITS = 128;

    private Secrets() {}

    private static SecretKey key() throws Exception {
        KeyStore ks = KeyStore.getInstance("AndroidKeyStore");
        ks.load(null);
        if (ks.containsAlias(ALIAS)) {
            return ((KeyStore.SecretKeyEntry) ks.getEntry(ALIAS, null)).getSecretKey();
        }
        KeyGenerator g = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
        g.init(new KeyGenParameterSpec.Builder(ALIAS, KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .setKeySize(256)
                .build());
        return g.generateKey();
    }

    /** the file for id (letters, digits and '-' only), or null */
    private static File file(Context c, String id) {
        if (id == null || id.isEmpty() || !id.matches("[A-Za-z0-9-]+")) return null;
        File dir = new File(c.getNoBackupFilesDir(), "secrets");
        if (!dir.isDirectory() && !dir.mkdirs()) return null;
        return new File(dir, id + ".bin");
    }

    /** the secret's text, or null: none, or it can't be decrypted (the Keystore's key gone) */
    static String load(Context c, String id) {
        File f = file(c, id);
        if (f == null || !f.isFile()) return null;
        byte[] all = null, plain = null;
        try (InputStream in = new FileInputStream(f)) {
            ByteArrayOutputStream b = new ByteArrayOutputStream();
            byte[] buf = new byte[1024];
            int n;
            while ((n = in.read(buf)) > 0) b.write(buf, 0, n);
            all = b.toByteArray();
            int ivLen = all.length > 0 ? all[0] & 0xff : 0;
            if (ivLen < 12 || all.length < 1 + ivLen + TAG_BITS / 8) return null;
            Cipher ci = Cipher.getInstance("AES/GCM/NoPadding");
            ci.init(Cipher.DECRYPT_MODE, key(), new GCMParameterSpec(TAG_BITS, all, 1, ivLen));
            plain = ci.doFinal(all, 1 + ivLen, all.length - 1 - ivLen);
            return new String(plain, StandardCharsets.UTF_8);
        } catch (Exception e) {
            Log.w(TAG, "secret " + id + " can't be read: " + e.getClass().getSimpleName());
            return null;
        } finally {
            if (plain != null) Arrays.fill(plain, (byte) 0);
        }
    }

    /** keeps text as the secret ("" deletes it); false if it couldn't */
    static boolean save(Context c, String id, String text) {
        File f = file(c, id);
        if (f == null) return false;
        if (text == null || text.isEmpty()) return !f.exists() || f.delete();
        byte[] plain = text.getBytes(StandardCharsets.UTF_8);
        File tmp = new File(f.getPath() + ".new");
        try {
            Cipher ci = Cipher.getInstance("AES/GCM/NoPadding");
            ci.init(Cipher.ENCRYPT_MODE, key());
            byte[] iv = ci.getIV(), sealed = ci.doFinal(plain);
            try (FileOutputStream out = new FileOutputStream(tmp)) {
                out.write(iv.length);
                out.write(iv);
                out.write(sealed);
                out.getFD().sync();
            }
            if (!tmp.renameTo(f)) throw new java.io.IOException("rename");
            return true;
        } catch (Exception e) {
            Log.w(TAG, "secret " + id + " can't be kept: " + e.getClass().getSimpleName());
            tmp.delete();
            return false;
        } finally {
            Arrays.fill(plain, (byte) 0);
        }
    }
}
