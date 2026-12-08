package com.nailong.flappyreload;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;

/* 零依赖原生 ContentProvider：为 Android 7~16 安全提供本地更新 APK 文件句柄 */
public class ApkFileProvider extends ContentProvider {

    public static final String AUTHORITY = "com.nailong.flappyreload.apkprovider";

    @Override
    public boolean onCreate() {
        return true;
    }

    private File resolveApk(Uri uri) {
        if (getContext() == null) return null;
        return new File(getContext().getFilesDir(), "update.apk");
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        File f = resolveApk(uri);
        if (f == null || !f.exists()) {
            throw new FileNotFoundException("update.apk not found");
        }
        return ParcelFileDescriptor.open(f, ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override
    public String getType(Uri uri) {
        return "application/vnd.android.package-archive";
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection,
                        String[] selectionArgs, String sortOrder) {
        File f = resolveApk(uri);
        MatrixCursor mc = new MatrixCursor(new String[]{
                OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE
        });
        if (f != null && f.exists()) {
            mc.addRow(new Object[]{"flappy-nailong-reload.apk", f.length()});
        }
        return mc;
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) { return null; }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs) { return 0; }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) { return 0; }
}
