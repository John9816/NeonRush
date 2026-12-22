package com.neonrush.game;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.util.List;

/**
 * 零依赖、只读、单文件限定的 APK ContentProvider。
 *
 * 安全设计：
 * 1. AndroidManifest 中 exported="false"、grantUriPermissions="true"，仅通过系统安装 Intent 临时授权读取；
 * 2. 仅接受完全匹配的 URI：content://<packageName>.updateprovider/update/neonrush-update.apk；
 * 3. 校验 encodedPath、decodedPath、pathSegments、authority，并拒绝任何非只读模式；
 * 4. 校验文件规范路径（CanonicalPath）严格位于应用私有缓存 updates/ 目录下，杜绝路径穿越与符号链接越权读取。
 */
public final class UpdateApkProvider extends ContentProvider {

    public static final String APK_MIME_TYPE = "application/vnd.android.package-archive";
    private static final String UPDATES_SUBDIR = "updates";
    private static final String APK_FILENAME = "neonrush-update.apk";
    private static final String PART_FILENAME = "neonrush-update.apk.part";

    public static String getAuthority(Context context) {
        return context.getPackageName() + ".updateprovider";
    }

    public static Uri getApkUri(Context context) {
        return new Uri.Builder()
                .scheme("content")
                .authority(getAuthority(context))
                .appendPath("update")
                .appendPath(APK_FILENAME)
                .build();
    }

    public static File getUpdatesDir(Context context) {
        return new File(context.getCacheDir(), UPDATES_SUBDIR);
    }

    public static File getApkFile(Context context) {
        return new File(getUpdatesDir(context), APK_FILENAME);
    }

    public static File getPartFile(Context context) {
        return new File(getUpdatesDir(context), PART_FILENAME);
    }

    /** 清理历史下载残留文件（不抛出异常）。 */
    public static void cleanupFiles(Context context) {
        final File dir = getUpdatesDir(context);
        if (!dir.isDirectory()) {
            return;
        }
        deleteQuietly(getPartFile(context));
        deleteQuietly(getApkFile(context));
    }

    public static void deleteQuietly(File file) {
        if (file != null && file.exists()) {
            //noinspection ResultOfMethodCallIgnored
            file.delete();
        }
    }

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public String getType(Uri uri) {
        return isValidApkUri(uri) ? APK_MIME_TYPE : null;
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection, String[] selectionArgs, String sortOrder) {
        final File file;
        try {
            file = resolveVerifiedApkFile(uri);
        } catch (FileNotFoundException e) {
            return new MatrixCursor(new String[]{OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE});
        }

        final String[] cols = (projection != null && projection.length > 0)
                ? projection
                : new String[]{OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE};

        final String[] outCols = new String[cols.length];
        final Object[] values = new Object[cols.length];
        int count = 0;
        for (String col : cols) {
            if (OpenableColumns.DISPLAY_NAME.equals(col)) {
                outCols[count] = OpenableColumns.DISPLAY_NAME;
                values[count] = APK_FILENAME;
                count++;
            } else if (OpenableColumns.SIZE.equals(col)) {
                outCols[count] = OpenableColumns.SIZE;
                values[count] = file.length();
                count++;
            }
        }

        final String[] trimmedCols = new String[count];
        final Object[] trimmedVals = new Object[count];
        System.arraycopy(outCols, 0, trimmedCols, 0, count);
        System.arraycopy(values, 0, trimmedVals, 0, count);

        final MatrixCursor cursor = new MatrixCursor(trimmedCols, 1);
        cursor.addRow(trimmedVals);
        return cursor;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        if (!"r".equals(mode)) {
            throw new SecurityException("仅允许只读访问更新安装包");
        }
        final File apkFile = resolveVerifiedApkFile(uri);
        return ParcelFileDescriptor.open(apkFile, ParcelFileDescriptor.MODE_READ_ONLY);
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        throw new UnsupportedOperationException("只读内容提供者不支持写入");
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs) {
        throw new UnsupportedOperationException("只读内容提供者不支持删除");
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) {
        throw new UnsupportedOperationException("只读内容提供者不支持修改");
    }

    private boolean isValidApkUri(Uri uri) {
        final Context context = getContext();
        if (context == null || uri == null) {
            return false;
        }
        if (!"content".equals(uri.getScheme())) {
            return false;
        }
        if (!getAuthority(context).equals(uri.getAuthority())) {
            return false;
        }
        if (uri.getEncodedQuery() != null || uri.getEncodedFragment() != null) {
            return false;
        }
        if (!UpdateManifest.isAllowedProviderPath(uri.getEncodedPath())) {
            return false;
        }
        if (!UpdateManifest.isAllowedProviderPath(uri.getPath())) {
            return false;
        }
        final List<String> segments = uri.getPathSegments();
        return segments != null
                && segments.size() == 2
                && "update".equals(segments.get(0))
                && APK_FILENAME.equals(segments.get(1));
    }

    private File resolveVerifiedApkFile(Uri uri) throws FileNotFoundException {
        if (!isValidApkUri(uri)) {
            throw new SecurityException("非法更新安装包 URI");
        }
        final Context context = getContext();
        if (context == null) {
            throw new FileNotFoundException("上下文不可用");
        }
        try {
            final File expectedDir = getUpdatesDir(context).getCanonicalFile();
            final File rawApk = new File(expectedDir, APK_FILENAME);
            final File canonicalApk = rawApk.getCanonicalFile();
            if (!expectedDir.equals(canonicalApk.getParentFile())
                    || !APK_FILENAME.equals(canonicalApk.getName())) {
                throw new SecurityException("文件路径越权");
            }
            if (!canonicalApk.isFile() || !canonicalApk.canRead()) {
                throw new FileNotFoundException("更新安装包不存在或不可读");
            }
            return canonicalApk;
        } catch (IOException e) {
            throw new FileNotFoundException("无法定位更新安装包");
        }
    }
}
