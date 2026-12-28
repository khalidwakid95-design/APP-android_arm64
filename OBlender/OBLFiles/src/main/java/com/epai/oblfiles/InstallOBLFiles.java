package com.epai.oblfiles;

import android.content.Context;
import android.content.res.AssetManager;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;

public class InstallOBLFiles {
    private final String TAG = "InstallOBLFiles";
    private static final String AUTOSAVE_GUARD_ASSET = "autosave_guard/obl_autosave_guard.py";
    private static final String AUTOSAVE_GUARD_REL = ".config/blender/3.6/scripts/startup/obl_autosave_guard.py";
    private static final String UI_SCALE_SCRIPT_ASSET = "ui_scale/obl_ui_scale.py";
    private static final String UI_SCALE_SCRIPT_REL = ".config/blender/3.6/scripts/startup/obl_ui_scale.py";
    private static final String BRIDGE_ASSET = "ui_scale/obl_bridge.py";
    private static final String BRIDGE_REL = "obl_bridge.py";
    private static final String DEFAULT_PREFS_ASSET = "ui_scale/userpref.blend";
    private static final String USER_PREFS_REL = ".config/blender/3.6/config/userpref.blend";
    /** Fixed interface scale (physical UI size relative to Blender's default 100%). */
    private static final float UI_SCALE_TARGET = 0.85f;
    /** Byte offsets inside the USER block (Blender 3.6.22 arm64). */
    private static final int USERDEF_UI_SCALE_OFFSET = 8520;
    private static final int USERDEF_UIFLAG_OFFSET = 8484;
    private static final int USERDEF_RENDER_DISPLAY_OFFSET = 12114;
    private static final int USERDEF_FILEBROWSER_DISPLAY_OFFSET = 12115;
    /** eUserDef.uiflag bit: disable Blender's own startup splash screen. */
    private static final int USER_SPLASH_DISABLE_BIT = 1 << 27;
    /** USER_RENDER_DISPLAY_SCREEN = Maximized Area (not new window). */
    private static final int RENDER_DISPLAY_MAXIMIZED = 1;
    /** USER_TEMP_SPACE_DISPLAY_FULLSCREEN (identifier SCREEN) = Maximized Area. */
    private static final int FILEBROWSER_DISPLAY_MAXIMIZED = 0;

    private boolean copyAssetOverwrite(AssetManager theAssetMgr,
                                       String thePathFrom,
                                       String thePathTo) {
        InputStream aStreamIn = null;
        OutputStream aStreamOut = null;
        String tmpPath = thePathTo + ".tmp";
        try {
            File aFileTo = new File(thePathTo);
            File aParent = aFileTo.getParentFile();
            if (aParent != null && !aParent.exists()) {
                aParent.mkdirs();
            }
            aStreamIn = theAssetMgr.open(thePathFrom);
            aStreamOut = new FileOutputStream(tmpPath);
            FileUtils.copyStreamContent(aStreamIn, aStreamOut);
            aStreamOut.flush();
            aStreamOut.close();
            aStreamOut = null;
            aStreamIn.close();
            aStreamIn = null;
            File aTmpFile = new File(tmpPath);
            if (aFileTo.exists()) {
                aFileTo.delete();
            }
            if (!aTmpFile.renameTo(aFileTo)) {
                InputStream fallbackIn = theAssetMgr.open(thePathFrom);
                OutputStream fallbackOut = new FileOutputStream(aFileTo);
                FileUtils.copyStreamContent(fallbackIn, fallbackOut);
                fallbackIn.close();
                fallbackOut.flush();
                fallbackOut.close();
                aTmpFile.delete();
            }
            Log.i(TAG, "asset copied " + thePathFrom + " -> " + thePathTo);
            return true;
        } catch (Exception theError) {
            theError.printStackTrace();
            if (aStreamIn != null) { try { aStreamIn.close(); } catch (Exception ignored) {} }
            if (aStreamOut != null) { try { aStreamOut.close(); } catch (Exception ignored) {} }
            new File(tmpPath).delete();
            return false;
        }
    }

    private void installStartupScripts(Context context, AssetManager assetManager, String homePath) {
        try {
            String[][] scripts = {
                    {AUTOSAVE_GUARD_ASSET, AUTOSAVE_GUARD_REL, "obl_autosave_guard.py"},
                    {UI_SCALE_SCRIPT_ASSET, UI_SCALE_SCRIPT_REL, "obl_ui_scale.py"},
            };
            File systemStartup = new File(context.getFilesDir(), "scripts/startup");
            for (String[] s : scripts) {
                File userScript = new File(homePath, s[1]);
                copyAssetOverwrite(assetManager, s[0], userScript.getAbsolutePath());
                // Also seed the app-private Blender system scripts/startup directory as a fallback.
                File systemScript = new File(systemStartup, s[2]);
                copyAssetOverwrite(assetManager, s[0], systemScript.getAbsolutePath());
            }
        } catch (Exception e) {
            Log.e(TAG, "installStartupScripts failed", e);
        }
    }

    private static byte[] readAllBytes(File file) throws Exception {
        FileInputStream in = new FileInputStream(file);
        try {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[8192];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
            }
            return out.toByteArray();
        } finally {
            try { in.close(); } catch (Exception ignored) {}
        }
    }

    private static long readUInt32LE(byte[] b, int off) {
        return (b[off] & 0xFFL) | ((b[off + 1] & 0xFFL) << 8) |
                ((b[off + 2] & 0xFFL) << 16) | ((b[off + 3] & 0xFFL) << 24);
    }

    private static float readFloatLE(byte[] b, int off) {
        return Float.intBitsToFloat((int) readUInt32LE(b, off));
    }

    private static int readIntLE(byte[] b, int off) {
        return (int) readUInt32LE(b, off);
    }

    private static void writeIntLE(byte[] b, int off, int bits) {
        b[off] = (byte) (bits & 0xFF);
        b[off + 1] = (byte) ((bits >>> 8) & 0xFF);
        b[off + 2] = (byte) ((bits >>> 16) & 0xFF);
        b[off + 3] = (byte) ((bits >>> 24) & 0xFF);
    }

    private static void writeFloatLE(byte[] b, int off, float v) {
        writeIntLE(b, off, Float.floatToRawIntBits(v));
    }

    private static boolean writeFileAtomic(File file, byte[] data) {
        File tmp = new File(file.getParentFile(), file.getName() + ".scale_tmp");
        boolean renamed = false;
        try {
            FileOutputStream out = new FileOutputStream(tmp);
            out.write(data);
            out.flush();
            out.close();
            if (tmp.renameTo(file)) {
                renamed = true;
            }
        } catch (Exception e) {
            Log.e("InstallOBLFiles", "writeFileAtomic rename path failed", e);
        } finally {
            if (renamed) {
                tmp.delete();
            }
        }
        if (renamed) {
            return true;
        }
        try {
            RandomAccessFile raf = new RandomAccessFile(file, "rw");
            try {
                raf.setLength(data.length);
                raf.seek(0);
                raf.write(data);
                raf.getFD().sync();
            } finally {
                raf.close();
            }
            tmp.delete();
            return true;
        } catch (Exception e) {
            Log.e("InstallOBLFiles", "writeFileAtomic in-place write failed", e);
            tmp.delete();
            return false;
        }
    }

    /**
     * Rewrites userpref.blend before Blender starts:
     * - UserDef.ui_scale -> 0.85 only for the first SA migration (user changes persist later)
     * - USER_SPLASH_DISABLE bit (no Blender splash on every restart)
     * - render/filebrowser display type -> Maximized Area (no unclosable windows)
     * Compressed/unknown prefs are replaced with the bundled normalized defaults.
     */
    private void patchPrefsUiScale(AssetManager assetManager, File prefFile, boolean forceUiScale) {
        byte[] data;
        try {
            data = readAllBytes(prefFile);
        } catch (Exception e) {
            Log.e(TAG, "cannot read userpref", e);
            return;
        }
        String header = (data.length >= 12) ? new String(data, 0, 12, java.nio.charset.StandardCharsets.US_ASCII) : "";
        if (!(header.startsWith("BLENDER-v306") || header.startsWith("BLENDER-V306"))) {
            Log.w(TAG, "userpref is not plain Blender 3.6 (" + header + "), replacing with bundled defaults");
            copyAssetOverwrite(assetManager, DEFAULT_PREFS_ASSET, prefFile.getAbsolutePath());
            return;
        }
        int pos = 12;
        boolean found = false;
        while (pos + 24 <= data.length) {
            String code = new String(data, pos, 4, java.nio.charset.StandardCharsets.US_ASCII);
            long size = readUInt32LE(data, pos + 4);
            int dataOff = pos + 24;
            if (size > (long) data.length - dataOff) {
                break;
            }
            if ("USER".equals(code)) {
                int needed = Math.max(USERDEF_UI_SCALE_OFFSET + 4,
                        Math.max(USERDEF_UIFLAG_OFFSET + 4, USERDEF_RENDER_DISPLAY_OFFSET + 2));
                if (size > needed) {
                    int uiOff = dataOff + USERDEF_UI_SCALE_OFFSET;
                    float cur = readFloatLE(data, uiOff);
                    if (cur >= 0.25f && cur <= 4.0f) {
                        found = true;
                        boolean changed = false;
                        StringBuilder what = new StringBuilder();
                        if (forceUiScale && Math.abs(cur - UI_SCALE_TARGET) > 0.0005f) {
                            writeFloatLE(data, uiOff, UI_SCALE_TARGET);
                            changed = true;
                            what.append(" ui_scale ").append(cur).append("->").append(UI_SCALE_TARGET);
                        }
                        int flagOff = dataOff + USERDEF_UIFLAG_OFFSET;
                        int uiflag = readIntLE(data, flagOff);
                        if ((uiflag & USER_SPLASH_DISABLE_BIT) == 0) {
                            writeIntLE(data, flagOff, uiflag | USER_SPLASH_DISABLE_BIT);
                            changed = true;
                            what.append(" splash->off");
                        }
                        int renderOff = dataOff + USERDEF_RENDER_DISPLAY_OFFSET;
                        int fbOff = dataOff + USERDEF_FILEBROWSER_DISPLAY_OFFSET;
                        if (data[renderOff] != RENDER_DISPLAY_MAXIMIZED) {
                            what.append(" render_display ").append(data[renderOff]).append("->").append(RENDER_DISPLAY_MAXIMIZED);
                            data[renderOff] = (byte) RENDER_DISPLAY_MAXIMIZED;
                            changed = true;
                        }
                        if (data[fbOff] != FILEBROWSER_DISPLAY_MAXIMIZED) {
                            what.append(" filebrowser_display ").append(data[fbOff]).append("->").append(FILEBROWSER_DISPLAY_MAXIMIZED);
                            data[fbOff] = (byte) FILEBROWSER_DISPLAY_MAXIMIZED;
                            changed = true;
                        }
                        if (changed) {
                            if (writeFileAtomic(prefFile, data)) {
                                Log.i(TAG, "userpref patched:" + what);
                            } else {
                                Log.w(TAG, "could not write patched userpref");
                            }
                        } else {
                            Log.i(TAG, "userpref already normalized");
                        }
                    }
                }
                break;
            }
            if ("ENDB".equals(code)) {
                break;
            }
            long padded = (size + 7L) & ~7L;
            if (padded > Integer.MAX_VALUE) {
                break;
            }
            pos = dataOff + (int) padded;
        }
        if (!found) {
            Log.w(TAG, "USER/ui_scale not found, replacing userpref with bundled defaults");
            copyAssetOverwrite(assetManager, DEFAULT_PREFS_ASSET, prefFile.getAbsolutePath());
        }
    }

    /**
     * Bakes the UI-scale fix into the app:
     * - seeds userpref.blend if it is missing;
     * - normalizes saved ui_scale and temporary-editor/splash prefs before Blender starts;
     * - installs startup scripts that re-apply the same settings at runtime;
     * - installs obl_bridge.py so Android onPause can request an immediate autosave.
     * Safe to call on every launch (idempotent).
     */
    public void ensureUiScale(Context context, AssetManager assetManager, String homePath) {
        if (homePath == null || homePath.length() == 0) {
            return;
        }
        try {
            File userScript = new File(homePath, UI_SCALE_SCRIPT_REL);
            File systemStartup = new File(context.getFilesDir(), "scripts/startup");
            File systemScript = new File(systemStartup, "obl_ui_scale.py");
            // True on every launch after our SA build was installed once. Existing
            // devices already had their legacy ui_scale normalized then; from now on
            // the user's own saved interface scale must be respected.
            boolean hadSaScripts = userScript.exists() || systemScript.exists();

            copyAssetOverwrite(assetManager, UI_SCALE_SCRIPT_ASSET, userScript.getAbsolutePath());
            copyAssetOverwrite(assetManager, UI_SCALE_SCRIPT_ASSET, systemScript.getAbsolutePath());
            // Bridge used by native creator.cc for Java -> Python dispatch on background.
            File bridgeScript = new File(homePath, BRIDGE_REL);
            copyAssetOverwrite(assetManager, BRIDGE_ASSET, bridgeScript.getAbsolutePath());

            File prefFile = new File(homePath, USER_PREFS_REL);
            if (!prefFile.exists() || prefFile.length() < 4096) {
                Log.i(TAG, "userpref missing, seeding default prefs with ui_scale=" + UI_SCALE_TARGET);
                copyAssetOverwrite(assetManager, DEFAULT_PREFS_ASSET, prefFile.getAbsolutePath());
                return;
            }
            patchPrefsUiScale(assetManager, prefFile, !hadSaScripts);
        } catch (Exception e) {
            Log.e(TAG, "ensureUiScale failed", e);
        }
    }

    private boolean copyAsset(AssetManager theAssetMgr,
                              String thePathFrom,
                              String thePathTo) {
        try {
            Log.i(TAG, "copyAsset 1 " + thePathFrom + " " + thePathTo);
            File aFileTo = new File(thePathTo);
            InputStream aStreamIn = theAssetMgr.open(thePathFrom);
            boolean newFile = aFileTo.createNewFile();
            if (!newFile) {
                return false;
            }
            Log.i(TAG, "copyAsset 2 " + thePathFrom + " " + thePathTo);
            OutputStream aStreamOut = new FileOutputStream(thePathTo);
            FileUtils.copyStreamContent(aStreamIn, aStreamOut);
            aStreamIn.close();
            aStreamIn = null;
            aStreamOut.flush();
            aStreamOut.close();
            aStreamOut = null;
            Log.i(TAG, "copyAsset 3 " + thePathFrom + " " + thePathTo);
            return true;
        } catch (Exception theError) {
            theError.printStackTrace();
            return false;
        }
    }

    private boolean copyAssetFolder(AssetManager theAssetMgr,
                                    String theAssetFolder,
                                    String theFolderPathTo) {
        try {
            Log.i(TAG, "copyAssetFolder 1 " + theAssetFolder + " " + theFolderPathTo);
            String[] aFiles = theAssetMgr.list(theAssetFolder);
            File aFolder = new File(theFolderPathTo);
            if (aFolder.exists()) {
                return true;
            }
            boolean mkdirs = aFolder.mkdirs();
            boolean isOk = true;
            for (String aFileIter : aFiles) {
                Log.i(TAG, "copyAssetFolder 2 " + theAssetFolder + " " + theFolderPathTo + " " + theAssetFolder + File.separator + aFileIter);
                if (theAssetMgr.list(theAssetFolder + File.separator + aFileIter).length < 1) {
                    String stringFilePathTo = theFolderPathTo + "/" + aFileIter;
                    if (!FileUtils.exist(stringFilePathTo)) {
                        Log.i(TAG, "copyAssetFolder 3 " + theAssetFolder + " " + theFolderPathTo);
                        isOk &= copyAsset(theAssetMgr,
                                theAssetFolder + "/" + aFileIter,
                                stringFilePathTo);
                    }
                } else {
                    isOk &= copyAssetFolder(theAssetMgr,
                            theAssetFolder + "/" + aFileIter,
                            theFolderPathTo + "/" + aFileIter);
                }
            }
            return isOk;
        } catch (Exception theError) {
            theError.printStackTrace();
            return false;
        }
    }

    private static void deleteRecursively(File f) {
        if (f == null || !f.exists()) {
            return;
        }
        if (f.isDirectory()) {
            File[] children = f.listFiles();
            if (children != null) {
                for (File c : children) {
                    deleteRecursively(c);
                }
            }
        }
        if (!f.delete()) {
            Log.w("InstallOBLFiles", "could not delete " + f.getAbsolutePath());
        }
    }

    /**
     * copyAssetFolder() skips a folder as soon as the target directory exists, so a
     * partial/interrupted first extraction (or an early scripts/startup dir created
     * by the guard installer) leaves Blender without core system scripts/keymaps.
     * Only treat the folder as done when its sentinel file is really present.
     */
    private boolean ensureAssetFolder(AssetManager am, String assetDir, String targetDir, String sentinelRel) {
        File target = new File(targetDir);
        File sentinel = new File(target, sentinelRel);
        if (sentinel.exists()) {
            return true;
        }
        if (target.exists()) {
            Log.w(TAG, "asset folder incomplete (" + targetDir + " missing " + sentinelRel + "), re-extracting");
            deleteRecursively(target);
        }
        return copyAssetFolder(am, assetDir, targetDir);
    }

    public class OBLFilePath {
        public String mStringHomePath;
        public String mStringConfigPath;
    }

    public OBLFilePath installOBLFiles(Context context) {
        OBLFilePath oblFilePath = new OBLFilePath();
        AssetManager assetManager = context.getAssets();
        {
            //  创建home文件夹
            oblFilePath.mStringHomePath = FileUtils.getExternStorageDir(context, "") + File.separator;
            String[] stringsAppRootFilesFolders = {
                    "examples", "Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos"
            };
            for (String stringFolder : stringsAppRootFilesFolders) {
                copyAssetFolder(assetManager, stringFolder, oblFilePath.mStringHomePath + stringFolder);
            }
        }
        {
            oblFilePath.mStringConfigPath = context.getFilesDir().getAbsolutePath() + File.separator;
            // Extract the system scripts FIRST (with sentinel checks). Previously the
            // autosave guard created files/scripts/startup before this loop ran, which
            // made copyAssetFolder("scripts") skip everything: no keymaps, no bpy_types,
            // no startup scripts. Keep the guard/UI-scale installers after this block.
            ensureAssetFolder(assetManager, "python", oblFilePath.mStringConfigPath + "python",
                    "lib/python3.11/os.py");
            ensureAssetFolder(assetManager, "4.0", oblFilePath.mStringConfigPath + "4.0",
                    "config/datafiles/colormanagement/config.ocio");
            ensureAssetFolder(assetManager, "scripts", oblFilePath.mStringConfigPath + "scripts",
                    "modules/bpy_types.py");
            ensureAssetFolder(assetManager, "usd", oblFilePath.mStringConfigPath + "usd",
                    "plugin/usd/ar/resources/plugInfo.json");
        }
        // Always install/update the baked-in autosave/resume guard + UI scale script.
        installStartupScripts(context, assetManager, oblFilePath.mStringHomePath);
        ensureUiScale(context, assetManager, oblFilePath.mStringHomePath);
        return oblFilePath;
    }
}
