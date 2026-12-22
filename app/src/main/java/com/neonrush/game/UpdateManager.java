package com.neonrush.game;

import android.content.Context;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.StatFs;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.SocketTimeoutException;
import java.net.URI;
import java.net.URL;
import java.net.UnknownHostException;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.atomic.AtomicBoolean;

import javax.net.ssl.SSLException;

/**
 * 零依赖在线更新管理器。
 *
 * 负责后台检查清单、校验安全规则、流式下载 APK、实时计算 SHA-256、
 * 检查磁盘空间并在主线程回调状态，避免阻塞渲染线程与 UI 线程。
 */
public final class UpdateManager {

    private static final String TAG = "NeonRushUpdate";

    private static final int CHECK_CONNECT_TIMEOUT_MS = 10_000;
    private static final int CHECK_READ_TIMEOUT_MS = 10_000;
    private static final int DOWNLOAD_CONNECT_TIMEOUT_MS = 15_000;
    private static final int DOWNLOAD_READ_TIMEOUT_MS = 20_000;
    private static final int MAX_REDIRECTS = 3;
    private static final int IO_BUFFER_SIZE = 16 * 1024;
    private static final long DISK_HEADROOM_BYTES = 8L * 1024L * 1024L;
    private static final long PROGRESS_THROTTLE_MS = 100L;

    public interface Listener {
        void onCheckStarted(boolean manual);
        void onUpToDate(boolean manual, String currentVersion);
        void onUpdateAvailable(boolean manual, UpdateManifest manifest);
        void onCheckFailed(boolean manual, String chineseMessage);
        void onDownloadStarted(UpdateManifest manifest);
        void onDownloadProgress(long downloadedBytes, long totalBytes, int percent);
        void onVerifying(UpdateManifest manifest);
        void onDownloadVerified(UpdateManifest manifest);
        void onDownloadCancelled(UpdateManifest manifest);
        void onDownloadFailed(UpdateManifest manifest, String chineseMessage);
    }

    public interface VerifyCallback {
        void onVerified(UpdateManifest manifest);
        void onVerifyFailed(UpdateManifest manifest, String chineseMessage);
    }

    private enum State {
        IDLE,
        CHECKING,
        DOWNLOADING,
        VERIFYING
    }

    private final Context appContext;
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private final ExecutorService executor = Executors.newSingleThreadExecutor(r -> {
        Thread t = new Thread(r, "neonrush-updater");
        t.setDaemon(true);
        return t;
    });

    private static final class TaskToken {
        final AtomicBoolean cancelled = new AtomicBoolean(false);
    }

    private final Object stateLock = new Object();
    private State state = State.IDLE;
    private boolean activeCheckManual;
    private volatile TaskToken activeToken;
    private volatile HttpURLConnection activeConnection;
    private volatile boolean destroyed;
    private volatile Listener listener;

    private final String currentVersionName;
    private final long currentVersionCode;

    public UpdateManager(Context context, Listener listener) {
        this.appContext = context.getApplicationContext();
        this.listener = listener;

        String vName = "1.1.0";
        long vCode = 2L;
        try {
            PackageInfo pi = appContext.getPackageManager()
                    .getPackageInfo(appContext.getPackageName(), 0);
            if (pi.versionName != null && !pi.versionName.trim().isEmpty()) {
                vName = pi.versionName.trim();
            }
            vCode = readVersionCode(pi);
        } catch (PackageManager.NameNotFoundException e) {
            Log.w(TAG, "无法读取包版本信息，使用默认值", e);
        }
        this.currentVersionName = vName;
        this.currentVersionCode = vCode;
    }

    @SuppressWarnings("deprecation")
    private static long readVersionCode(PackageInfo pi) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            return pi.getLongVersionCode();
        }
        return pi.versionCode;
    }

    public String getCurrentVersionName() {
        return currentVersionName;
    }

    public long getCurrentVersionCode() {
        return currentVersionCode;
    }

    public boolean isBusy() {
        synchronized (stateLock) {
            return state != State.IDLE;
        }
    }

    public boolean isDownloadingOrVerifying() {
        synchronized (stateLock) {
            return state == State.DOWNLOADING || state == State.VERIFYING;
        }
    }

    /** 异步检查更新；若后台静默检查进行中收到手动检查，则升级为手动并展示进度。 */
    public boolean checkForUpdate(boolean manual) {
        if (destroyed) {
            return false;
        }
        final TaskToken token;
        boolean promoted = false;
        synchronized (stateLock) {
            if (state == State.CHECKING) {
                if (manual && !activeCheckManual) {
                    activeCheckManual = true;
                    promoted = true;
                    token = null;
                } else {
                    return false;
                }
            } else if (state != State.IDLE) {
                return false;
            } else {
                state = State.CHECKING;
                activeCheckManual = manual;
                token = new TaskToken();
                activeToken = token;
            }
        }

        if (promoted) {
            postMain(() -> {
                Listener l = listener;
                if (l != null) {
                    l.onCheckStarted(true);
                }
            });
            return true;
        }

        postMain(() -> {
            Listener l = listener;
            if (l != null) {
                l.onCheckStarted(manual);
            }
        });

        try {
            executor.execute(() -> runCheckTask(token));
            return true;
        } catch (RuntimeException e) {
            resetToIdle(token);
            return false;
        }
    }

    /** 后台下载并校验 APK；已有任务时忽略重复点击。 */
    public boolean startDownload(UpdateManifest manifest) {
        if (destroyed || manifest == null) {
            return false;
        }
        if (!UpdateManifest.isValidDownloadUrl(manifest.downloadUrl)
                || !UpdateManifest.isValidSha256(manifest.sha256)) {
            postMain(() -> {
                Listener l = listener;
                if (l != null) {
                    l.onDownloadFailed(manifest, "更新清单安全校验未通过，已拒绝下载。");
                }
            });
            return false;
        }
        final TaskToken token;
        synchronized (stateLock) {
            if (state != State.IDLE) {
                return false;
            }
            state = State.DOWNLOADING;
            token = new TaskToken();
            activeToken = token;
        }

        postMain(() -> {
            Listener l = listener;
            if (l != null) {
                l.onDownloadStarted(manifest);
            }
        });

        try {
            executor.execute(() -> runDownloadTask(manifest, token));
            return true;
        } catch (RuntimeException e) {
            resetToIdle(token);
            return false;
        }
    }

    /** 取消当前检查或下载任务（在后台断开连接，避免主线程网络操作）。 */
    public void cancelCurrentTask() {
        final TaskToken token = activeToken;
        if (token != null && token.cancelled.compareAndSet(false, true)) {
            final HttpURLConnection conn = activeConnection;
            if (conn != null) {
                disconnectAsync(conn);
            }
        }
    }

    /** 从系统授权页返回后重新校验已下载的本地 APK，防止文件被清理或篡改。 */
    public boolean verifyDownloadedApk(UpdateManifest manifest, VerifyCallback callback) {
        if (destroyed || manifest == null || callback == null) {
            return false;
        }
        final TaskToken token;
        synchronized (stateLock) {
            if (state != State.IDLE) {
                return false;
            }
            state = State.VERIFYING;
            token = new TaskToken();
            activeToken = token;
        }
        try {
            executor.execute(() -> {
                boolean ok = false;
                String failMsg = null;
                try {
                    if (!UpdateManifest.isValidSha256(manifest.sha256)) {
                        UpdateApkProvider.cleanupFiles(appContext);
                        failMsg = "更新清单缺少有效校验值，已拒绝安装。";
                    } else {
                        final File apk = UpdateApkProvider.getApkFile(appContext);
                        if (!apk.isFile() || apk.length() != manifest.sizeBytes) {
                            UpdateApkProvider.cleanupFiles(appContext);
                            failMsg = "安装包缓存已失效，请重新下载更新。";
                        } else {
                            final String actualHex = computeFileSha256(apk);
                            if (!UpdateManifest.matchesSha256(manifest.sha256, actualHex)) {
                                UpdateApkProvider.cleanupFiles(appContext);
                                failMsg = "安装包完整性校验失败，已删除文件并中止安装。";
                            } else {
                                ok = true;
                            }
                        }
                    }
                } catch (Exception e) {
                    Log.w(TAG, "重新校验安装包失败", e);
                    UpdateApkProvider.cleanupFiles(appContext);
                    failMsg = "安装包校验异常，请重新下载更新。";
                } finally {
                    resetToIdle(token);
                }

                if (destroyed) {
                    return;
                }
                if (ok) {
                    postMain(() -> callback.onVerified(manifest));
                } else {
                    final String finalMsg = failMsg != null ? failMsg : "安装包校验异常，请重新下载更新。";
                    postMain(() -> callback.onVerifyFailed(manifest, finalMsg));
                }
            });
            return true;
        } catch (RuntimeException e) {
            resetToIdle(token);
            return false;
        }
    }

    /** Activity 销毁时释放线程、连接与回调引用。 */
    public void destroy() {
        destroyed = true;
        listener = null;
        cancelCurrentTask();
        mainHandler.removeCallbacksAndMessages(null);
        executor.shutdownNow();
    }

    // ------------------------------------------------------------ 后台检查
    private void runCheckTask(TaskToken token) {
        HttpURLConnection conn = null;
        UpdateManifest parsed = null;
        String errorMsg = null;
        final boolean wasCancelled;
        final boolean isManual;
        try {
            conn = openSafeConnection(
                    UpdateManifest.MANIFEST_URL,
                    CHECK_CONNECT_TIMEOUT_MS,
                    CHECK_READ_TIMEOUT_MS,
                    true,
                    token);

            final int code = conn.getResponseCode();
            if (code != HttpURLConnection.HTTP_OK) {
                throw new HttpStatusException(code);
            }

            final String body = readUtf8Bounded(conn.getInputStream(), UpdateManifest.MAX_MANIFEST_BYTES, token);
            if (!token.cancelled.get() && !destroyed) {
                parsed = UpdateManifest.parse(body);
            }
        } catch (UpdateManifest.ParseException e) {
            Log.w(TAG, "更新清单解析失败: " + e.getMessage());
            if (!token.cancelled.get() && !destroyed) {
                errorMsg = "更新清单解析失败：" + e.getMessage() + "。";
            }
        } catch (Exception e) {
            Log.w(TAG, "检查更新失败", e);
            if (!token.cancelled.get() && !destroyed) {
                errorMsg = mapNetworkError(e, true);
            }
        } finally {
            synchronized (stateLock) {
                isManual = activeCheckManual;
                wasCancelled = token.cancelled.get() || destroyed;
                if (activeToken == token) {
                    activeConnection = null;
                    activeToken = null;
                    activeCheckManual = false;
                    state = State.IDLE;
                }
            }
            if (conn != null) {
                conn.disconnect();
            }
        }

        if (wasCancelled) {
            return;
        }
        if (parsed != null) {
            final UpdateManifest manifest = parsed;
            if (manifest.isNewerThan(currentVersionCode)) {
                postMain(() -> {
                    Listener l = listener;
                    if (l != null) {
                        l.onUpdateAvailable(isManual, manifest);
                    }
                });
            } else {
                postMain(() -> {
                    Listener l = listener;
                    if (l != null) {
                        l.onUpToDate(isManual, currentVersionName);
                    }
                });
            }
        } else if (errorMsg != null) {
            final String finalMsg = errorMsg;
            postMain(() -> {
                Listener l = listener;
                if (l != null) {
                    l.onCheckFailed(isManual, finalMsg);
                }
            });
        }
    }

    // ------------------------------------------------------------ 后台下载与校验
    private void runDownloadTask(UpdateManifest manifest, TaskToken token) {
        HttpURLConnection conn = null;
        final File updatesDir = UpdateApkProvider.getUpdatesDir(appContext);
        final File partFile = UpdateApkProvider.getPartFile(appContext);
        final File apkFile = UpdateApkProvider.getApkFile(appContext);
        boolean verified = false;
        boolean cancelled = false;
        String errorMsg = null;

        try {
            if (!updatesDir.isDirectory() && !updatesDir.mkdirs()) {
                throw new StorageException("无法创建更新缓存目录，请检查存储权限或剩余空间。");
            }

            // 清理旧的残留文件
            UpdateApkProvider.deleteQuietly(partFile);
            UpdateApkProvider.deleteQuietly(apkFile);

            // 检查可用存储空间（APK 体积 + 8 MB 缓冲）
            final long requiredBytes = manifest.sizeBytes + DISK_HEADROOM_BYTES;
            final long availableBytes = queryAvailableBytes(updatesDir);
            if (availableBytes >= 0L && availableBytes < requiredBytes) {
                throw new StorageException("存储空间不足，至少需要 "
                        + UpdateManifest.formatSizeMb(requiredBytes) + " 可用空间。");
            }

            conn = openSafeConnection(
                    manifest.downloadUrl,
                    DOWNLOAD_CONNECT_TIMEOUT_MS,
                    DOWNLOAD_READ_TIMEOUT_MS,
                    false,
                    token);

            final int code = conn.getResponseCode();
            if (code != HttpURLConnection.HTTP_OK) {
                throw new HttpStatusException(code);
            }

            final long contentLength = conn.getContentLengthLong();
            if (contentLength > 0L && contentLength != manifest.sizeBytes) {
                throw new IntegrityException("服务器返回文件大小与更新清单不一致，已中止下载。");
            }

            final MessageDigest digest = MessageDigest.getInstance("SHA-256");
            long downloaded = 0L;
            int lastPercent = -1;
            long lastNotifyMs = 0L;

            try (InputStream in = conn.getInputStream();
                 FileOutputStream out = new FileOutputStream(partFile)) {
                final byte[] buf = new byte[IO_BUFFER_SIZE];
                int read;
                while ((read = in.read(buf)) != -1) {
                    if (token.cancelled.get() || destroyed) {
                        cancelled = true;
                        break;
                    }
                    downloaded += read;
                    if (downloaded > manifest.sizeBytes) {
                        throw new IntegrityException("下载体积超出清单声明，已删除文件并中止更新。");
                    }
                    out.write(buf, 0, read);
                    digest.update(buf, 0, read);

                    final int percent = (int) Math.min(100L, (downloaded * 100L) / manifest.sizeBytes);
                    final long now = System.currentTimeMillis();
                    if (percent != lastPercent && (now - lastNotifyMs >= PROGRESS_THROTTLE_MS || percent == 100)) {
                        lastPercent = percent;
                        lastNotifyMs = now;
                        final long dSnap = downloaded;
                        postMain(() -> {
                            Listener l = listener;
                            if (l != null && !token.cancelled.get()) {
                                l.onDownloadProgress(dSnap, manifest.sizeBytes, percent);
                            }
                        });
                    }
                }
                if (!cancelled) {
                    out.flush();
                    try {
                        out.getFD().sync();
                    } catch (IOException ignored) {
                        // 部分文件系统不支持 sync，忽略即可
                    }
                }
            }

            if (cancelled || token.cancelled.get() || destroyed) {
                cancelled = true;
                UpdateApkProvider.deleteQuietly(partFile);
            } else {
                synchronized (stateLock) {
                    state = State.VERIFYING;
                }
                postMain(() -> {
                    Listener l = listener;
                    if (l != null && !token.cancelled.get()) {
                        l.onVerifying(manifest);
                    }
                });

                if (downloaded != manifest.sizeBytes) {
                    throw new IntegrityException("安装包下载不完整，请检查网络后重试。");
                }

                final String actualSha256 = UpdateManifest.bytesToHexLower(digest.digest());
                if (!UpdateManifest.matchesSha256(manifest.sha256, actualSha256)) {
                    throw new IntegrityException("安装包校验失败，文件可能已损坏或被篡改，已自动删除并中止安装。");
                }

                UpdateApkProvider.deleteQuietly(apkFile);
                if (!partFile.renameTo(apkFile)) {
                    throw new StorageException("无法保存已校验的安装包，请检查存储空间后重试。");
                }
                verified = true;
            }
        } catch (Exception e) {
            UpdateApkProvider.deleteQuietly(partFile);
            UpdateApkProvider.deleteQuietly(apkFile);
            if (token.cancelled.get() || destroyed) {
                cancelled = true;
            } else {
                Log.w(TAG, "下载或校验更新失败", e);
                if (e instanceof StorageException || e instanceof IntegrityException) {
                    errorMsg = e.getMessage();
                } else {
                    errorMsg = mapNetworkError(e, false);
                }
            }
        } finally {
            final boolean cancelledNow;
            synchronized (stateLock) {
                cancelledNow = cancelled || token.cancelled.get() || destroyed;
                if (activeToken == token) {
                    activeConnection = null;
                    activeToken = null;
                    state = State.IDLE;
                }
            }
            if (conn != null) {
                conn.disconnect();
            }
            if (cancelledNow) {
                cancelled = true;
            }
        }

        if (destroyed) {
            return;
        }
        if (verified && !cancelled) {
            postMain(() -> {
                Listener l = listener;
                if (l != null) {
                    l.onDownloadVerified(manifest);
                }
            });
        } else if (cancelled) {
            postMain(() -> {
                Listener l = listener;
                if (l != null) {
                    l.onDownloadCancelled(manifest);
                }
            });
        } else if (errorMsg != null) {
            final String finalMsg = errorMsg;
            postMain(() -> {
                Listener l = listener;
                if (l != null) {
                    l.onDownloadFailed(manifest, finalMsg);
                }
            });
        }
    }

    // ------------------------------------------------------------ 网络与辅助工具
    private HttpURLConnection openSafeConnection(
            String initialUrl,
            int connectTimeoutMs,
            int readTimeoutMs,
            boolean noCache,
            TaskToken token) throws IOException {
        String currentUrl = initialUrl;
        for (int hop = 0; hop <= MAX_REDIRECTS; hop++) {
            if (token.cancelled.get() || destroyed) {
                throw new IOException("任务已取消");
            }
            if (!UpdateManifest.isValidManifestUrl(currentUrl)) {
                throw new SecurityException("请求地址未通过安全校验");
            }
            final HttpURLConnection conn = (HttpURLConnection) new URL(currentUrl).openConnection();
            try {
                conn.setRequestMethod("GET");
                conn.setConnectTimeout(connectTimeoutMs);
                conn.setReadTimeout(readTimeoutMs);
                conn.setInstanceFollowRedirects(false);
                conn.setRequestProperty("User-Agent", "NeonRush/" + currentVersionName + " (Android)");
                if (noCache) {
                    conn.setUseCaches(false);
                    conn.setRequestProperty("Cache-Control", "no-cache");
                }
                activeConnection = conn;
                if (token.cancelled.get() || destroyed) {
                    throw new IOException("任务已取消");
                }

                final int status = conn.getResponseCode();
                if (status == HttpURLConnection.HTTP_MOVED_PERM
                        || status == HttpURLConnection.HTTP_MOVED_TEMP
                        || status == HttpURLConnection.HTTP_SEE_OTHER
                        || status == 307
                        || status == 308) {
                    final String location = conn.getHeaderField("Location");
                    conn.disconnect();
                    if (location == null || location.trim().isEmpty()) {
                        throw new IOException("服务器重定向缺少目标地址");
                    }
                    try {
                        currentUrl = new URI(currentUrl).resolve(location.trim()).toString();
                    } catch (Exception e) {
                        throw new SecurityException("重定向地址格式非法");
                    }
                    if (!UpdateManifest.isValidDownloadUrl(currentUrl)) {
                        throw new SecurityException("重定向目标未通过域名与协议安全校验");
                    }
                    continue;
                }
                return conn;
            } catch (IOException | RuntimeException e) {
                conn.disconnect();
                throw e;
            }
        }
        throw new IOException("服务器重定向次数过多");
    }

    private String readUtf8Bounded(InputStream in, int maxBytes, TaskToken token) throws IOException {
        try (InputStream stream = in; ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            final byte[] buf = new byte[4096];
            int total = 0;
            int read;
            while ((read = stream.read(buf)) != -1) {
                if (token.cancelled.get() || destroyed) {
                    return "";
                }
                total += read;
                if (total > maxBytes) {
                    throw new IOException("更新清单体积超过安全上限");
                }
                out.write(buf, 0, read);
            }
            return out.toString(StandardCharsets.UTF_8.name());
        }
    }

    private static String computeFileSha256(File file) throws IOException, NoSuchAlgorithmException {
        final MessageDigest digest = MessageDigest.getInstance("SHA-256");
        try (InputStream in = new FileInputStream(file)) {
            final byte[] buf = new byte[IO_BUFFER_SIZE];
            int read;
            while ((read = in.read(buf)) != -1) {
                digest.update(buf, 0, read);
            }
        }
        return UpdateManifest.bytesToHexLower(digest.digest());
    }

    private static long queryAvailableBytes(File dir) {
        try {
            return new StatFs(dir.getAbsolutePath()).getAvailableBytes();
        } catch (RuntimeException e) {
            return -1L;
        }
    }

    private static String mapNetworkError(Exception e, boolean isCheck) {
        if (e instanceof SecurityException) {
            return e.getMessage() != null ? e.getMessage() : "地址未通过安全校验，已中止操作。";
        }
        if (e instanceof HttpStatusException) {
            int code = ((HttpStatusException) e).statusCode;
            return "更新服务器返回异常状态（代码 " + code + "），请稍后重试。";
        }
        if (e instanceof SocketTimeoutException) {
            return isCheck ? "检查更新超时，请检查网络后重试。" : "下载超时，请检查网络后重试。";
        }
        if (e instanceof UnknownHostException) {
            return "无法解析更新服务器地址，请检查网络连接。";
        }
        if (e instanceof SSLException) {
            return "安全连接建立失败，请检查系统时间或网络环境。";
        }
        if (e instanceof IOException) {
            String msg = e.getMessage();
            if (msg != null) {
                String lower = msg.toLowerCase(Locale.US);
                if (lower.contains("enospc") || lower.contains("no space left")) {
                    return "存储空间不足，下载已中断，请清理空间后重试。";
                }
            }
            return isCheck ? "网络连接失败，无法检查更新。" : "下载中断，请检查网络后重试。";
        }
        return isCheck ? "检查更新时发生异常，请稍后重试。" : "下载更新时发生异常，请稍后重试。";
    }

    private void resetToIdle(TaskToken token) {
        synchronized (stateLock) {
            if (activeToken == token) {
                activeConnection = null;
                activeToken = null;
                activeCheckManual = false;
                state = State.IDLE;
            }
        }
    }

    private void postMain(Runnable r) {
        if (destroyed) {
            return;
        }
        mainHandler.post(() -> {
            if (!destroyed) {
                r.run();
            }
        });
    }

    private static void disconnectAsync(HttpURLConnection conn) {
        Thread t = new Thread(() -> {
            try {
                conn.disconnect();
            } catch (Throwable ignored) {
                // 忽略关闭异常
            }
        }, "neonrush-net-cancel");
        t.setDaemon(true);
        t.start();
    }

    private static final class HttpStatusException extends IOException {
        private static final long serialVersionUID = 1L;
        final int statusCode;
        HttpStatusException(int statusCode) {
            super("HTTP " + statusCode);
            this.statusCode = statusCode;
        }
    }

    private static final class StorageException extends IOException {
        private static final long serialVersionUID = 1L;
        StorageException(String message) {
            super(message);
        }
    }

    private static final class IntegrityException extends IOException {
        private static final long serialVersionUID = 1L;
        IntegrityException(String message) {
            super(message);
        }
    }
}
