package com.neonrush.game;

import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.Intent;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import static com.neonrush.game.MainActivity.*;

final class UpdateController {
    private final MainActivity host;

    UpdateController(MainActivity host) {
        this.host = host;
    }

    private TextView updateTitleView;
    private TextView updateMetaView;
    private ScrollView updateMessageScroll;
    private ScrollView updateDialogScroll;
    private TextView updateMessageView;
    private LinearLayout updateProgressContainer;
    private MainActivity.ProgressBarView updateProgressBar;
    private TextView updateProgressText;
    private TextView updateNoticeView;
    private Button updatePrimaryButton;
    private Button updateSecondaryButton;

    UpdateManager updateManager;
    UpdateManifest latestAvailableManifest;
    UpdateManifest pendingInstallManifest;
    boolean forceUpdateRequired;
    boolean pendingAutoUpdatePrompt;
    boolean awaitingInstallPermission;
    boolean updateDialogLocked;

    FrameLayout updateOverlay;
    Button updateButton;
    // ---- online update overlay & flow -------------------------------------
    FrameLayout buildUpdateOverlay() {
        updateOverlay = host.createOverlay(COLOR_SCRIM);

        final LinearLayout panel = host.createPanel();
        final int maxPanelWidth = Math.min(host.dpi(440),
                Math.max(1, host.getResources().getDisplayMetrics().widthPixels - host.dpi(16)));
        panel.setMinimumWidth(0);
        panel.setPadding(host.dpi(26), host.dpi(20), host.dpi(26), host.dpi(20));

        updateTitleView = host.makeText("检查更新", 20f, COLOR_WHITE, Typeface.DEFAULT_BOLD);
        updateTitleView.setGravity(Gravity.CENTER);
        updateTitleView.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        panel.addView(updateTitleView, host.centerLp(0));

        updateMetaView = host.makeText("", 12f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        updateMetaView.setGravity(Gravity.CENTER_HORIZONTAL);
        panel.addView(updateMetaView, host.centerLp(8));

        updateMessageScroll = new ScrollView(host);
        updateMessageScroll.setVerticalScrollBarEnabled(true);
        updateMessageView = host.makeText("", 13f, COLOR_WHITE, Typeface.DEFAULT);
        updateMessageView.setTypeface(Typeface.DEFAULT);
        updateMessageView.setLineSpacing(host.dp(3f), 1.15f);
        updateMessageView.setGravity(Gravity.START);
        updateMessageScroll.addView(updateMessageView, new FrameLayout.LayoutParams(
                FrameLayout.LayoutParams.MATCH_PARENT, FrameLayout.LayoutParams.WRAP_CONTENT));
        final LinearLayout.LayoutParams scrollLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        scrollLp.topMargin = host.dpi(10);
        panel.addView(updateMessageScroll, scrollLp);

        updateProgressContainer = new LinearLayout(host);
        updateProgressContainer.setOrientation(LinearLayout.VERTICAL);
        updateProgressContainer.setGravity(Gravity.CENTER_HORIZONTAL);
        updateProgressContainer.setVisibility(View.GONE);

        updateProgressBar = host.new ProgressBarView(host);
        updateProgressContainer.addView(updateProgressBar,
                new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, host.dpi(12)));

        updateProgressText = host.makeText("准备下载…", 12f, COLOR_GREY, Typeface.DEFAULT_BOLD);
        updateProgressContainer.addView(updateProgressText, host.centerLp(8));

        final LinearLayout.LayoutParams progLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        progLp.gravity = Gravity.CENTER_HORIZONTAL;
        progLp.topMargin = host.dpi(12);
        panel.addView(updateProgressContainer, progLp);

        updateNoticeView = host.makeText("", 11f, COLOR_AMBER, Typeface.DEFAULT_BOLD);
        updateNoticeView.setGravity(Gravity.CENTER_HORIZONTAL);
        updateNoticeView.setVisibility(View.GONE);
        panel.addView(updateNoticeView, host.centerLp(8));

        final LinearLayout buttons = new LinearLayout(host);
        buttons.setOrientation(LinearLayout.HORIZONTAL);
        buttons.setGravity(Gravity.CENTER_HORIZONTAL);

        updatePrimaryButton = host.makeButton("确定", true, null);
        buttons.addView(updatePrimaryButton, new LinearLayout.LayoutParams(0, host.dpi(48), 1f));

        updateSecondaryButton = host.makeButton("稍后", false, null);
        final LinearLayout.LayoutParams secLp = new LinearLayout.LayoutParams(0, host.dpi(48), 1f);
        secLp.leftMargin = host.dpi(14);
        buttons.addView(updateSecondaryButton, secLp);

        final LinearLayout.LayoutParams btnRowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        btnRowLp.gravity = Gravity.CENTER_HORIZONTAL;
        btnRowLp.topMargin = host.dpi(16);
        panel.addView(buttons, btnRowLp);

        ScrollView dialogScroll = updateDialogScroll = new ScrollView(host);
        dialogScroll.addView(panel);
        FrameLayout.LayoutParams dialogLp = new FrameLayout.LayoutParams(
                maxPanelWidth, FrameLayout.LayoutParams.WRAP_CONTENT, Gravity.CENTER);
        updateOverlay.addView(dialogScroll, dialogLp);
        updateOverlay.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
            int width = Math.min(host.dpi(440), Math.max(1, r - l - host.dpi(16)));
            if (dialogLp.width == width) return;
            dialogLp.width = width;
            dialogScroll.setLayoutParams(dialogLp);
        });
        return updateOverlay;
    }

    boolean isActivityAlive() {
        return !host.isFinishing() && !host.isDestroyed();
    }

    void onManualCheckUpdateClicked() {
        if (updateManager == null || !isActivityAlive()) return;
        updateManager.checkForUpdate(true);
    }

    void hideUpdateOverlay() {
        if (updateOverlay != null) {
            host.setOverlayVisibleAnimated(updateOverlay, false);
        }
        updateDialogLocked = false;
    }

    private void configureUpdateScrollHeight(boolean tall) {
        final ViewGroup.LayoutParams rawLp = updateMessageScroll.getLayoutParams();
        if (rawLp instanceof LinearLayout.LayoutParams) {
            final LinearLayout.LayoutParams lp = (LinearLayout.LayoutParams) rawLp;
            lp.height = tall ? Math.min(host.dpi(96), Math.max(host.dpi(64),
                    host.getResources().getDisplayMetrics().heightPixels / 4)) : ViewGroup.LayoutParams.WRAP_CONTENT;
            updateMessageScroll.setLayoutParams(lp);
            updateMessageScroll.post(() -> updateMessageScroll.scrollTo(0, 0));
        }
    }

    private void showUpdateInfoDialog(
            String title,
            String meta,
            String message,
            String notice,
            boolean locked,
            boolean scrollable,
            String primaryLabel,
            View.OnClickListener primaryAction,
            String secondaryLabel,
            View.OnClickListener secondaryAction) {
        if (!isActivityAlive() || updateOverlay == null) return;
        updateDialogLocked = locked;
        updateTitleView.setText(title);

        if (meta != null && !meta.isEmpty()) {
            updateMetaView.setText(meta);
            updateMetaView.setVisibility(View.VISIBLE);
        } else {
            updateMetaView.setVisibility(View.GONE);
        }

        if (message != null && !message.isEmpty()) {
            updateMessageView.setText(message);
            updateMessageView.setGravity(scrollable ? Gravity.START : Gravity.CENTER_HORIZONTAL);
            updateMessageScroll.setVisibility(View.VISIBLE);
            configureUpdateScrollHeight(scrollable);
        } else {
            updateMessageScroll.setVisibility(View.GONE);
        }

        updateProgressContainer.setVisibility(View.GONE);

        if (notice != null && !notice.isEmpty()) {
            updateNoticeView.setText(notice);
            updateNoticeView.setVisibility(View.VISIBLE);
        } else {
            updateNoticeView.setVisibility(View.GONE);
        }

        if (primaryLabel != null) {
            updatePrimaryButton.setText(primaryLabel);
            updatePrimaryButton.setOnClickListener(primaryAction);
            updatePrimaryButton.setVisibility(View.VISIBLE);
        } else {
            updatePrimaryButton.setVisibility(View.GONE);
        }

        if (secondaryLabel != null) {
            updateSecondaryButton.setText(secondaryLabel);
            updateSecondaryButton.setOnClickListener(secondaryAction);
            updateSecondaryButton.setVisibility(View.VISIBLE);
            final LinearLayout.LayoutParams secLp =
                    (LinearLayout.LayoutParams) updateSecondaryButton.getLayoutParams();
            secLp.leftMargin = primaryLabel != null ? host.dpi(14) : 0;
            updateSecondaryButton.setLayoutParams(secLp);
        } else {
            updateSecondaryButton.setVisibility(View.GONE);
        }

        host.setOverlayVisibleAnimated(updateOverlay, true);
        updateDialogScroll.post(() -> updateDialogScroll.scrollTo(0, 0));
    }

    private void showCheckingDialog() {
        showUpdateInfoDialog(
                "检查更新",
                "当前版本 " + updateManager.getCurrentVersionName(),
                "正在获取最新版本信息，请稍候…",
                null,
                false,
                false,
                null, null,
                "取消", v -> {
                    updateManager.cancelCurrentTask();
                    hideUpdateOverlay();
                });
    }

    void showUpdateAvailableDialog(UpdateManifest manifest) {
        final String title = manifest.forceUpdate ? "需要更新" : "发现新版本";
        final String meta = "新版本 " + manifest.version
                + "  ·  大小 " + UpdateManifest.formatSizeMb(manifest.sizeBytes)
                + "（当前 " + updateManager.getCurrentVersionName() + "）";
        final String desc = (manifest.description == null || manifest.description.trim().isEmpty())
                ? "优化游戏体验并修复已知问题。"
                : manifest.description.trim();
        final String notice = manifest.forceUpdate ? "此版本为强制更新，需完成更新后方可继续游戏。" : null;

        showUpdateInfoDialog(
                title,
                meta,
                desc,
                notice,
                manifest.forceUpdate,
                true,
                "立即更新", v -> {
                    if (!updateManager.isBusy()) {
                        updateManager.startDownload(manifest);
                    }
                },
                manifest.forceUpdate ? null : "稍后",
                manifest.forceUpdate ? null : v -> hideUpdateOverlay());
    }

    private void showDownloadProgressDialog(UpdateManifest manifest) {
        if (!isActivityAlive() || updateOverlay == null) return;
        updateDialogLocked = true;
        updateTitleView.setText("正在下载更新");
        updateMetaView.setText("目标版本 " + manifest.version
                + "  ·  " + UpdateManifest.formatSizeMb(manifest.sizeBytes));
        updateMetaView.setVisibility(View.VISIBLE);
        updateMessageScroll.setVisibility(View.GONE);
        updateNoticeView.setVisibility(View.GONE);

        updateProgressBar.setProgress(0);
        updateProgressText.setText("正在连接服务器…（0%）");
        updateProgressContainer.setVisibility(View.VISIBLE);

        updatePrimaryButton.setVisibility(View.GONE);
        updateSecondaryButton.setText("取消下载");
        updateSecondaryButton.setOnClickListener(v -> updateManager.cancelCurrentTask());
        final LinearLayout.LayoutParams secLp =
                (LinearLayout.LayoutParams) updateSecondaryButton.getLayoutParams();
        secLp.leftMargin = 0;
        updateSecondaryButton.setLayoutParams(secLp);
        updateSecondaryButton.setVisibility(View.VISIBLE);

        host.setOverlayVisibleAnimated(updateOverlay, true);
        updateDialogScroll.post(() -> updateDialogScroll.scrollTo(0, 0));
    }

    private void showVerifyingDialog(UpdateManifest manifest) {
        showUpdateInfoDialog(
                "正在校验安装包",
                "版本 " + manifest.version,
                "下载已完成，正在核验文件完整性，请稍候…",
                null,
                true,
                false,
                null, null,
                null, null);
    }

    private void showInstallPermissionDialog(UpdateManifest manifest, boolean deniedAfterReturn) {
        final String title = deniedAfterReturn ? "未获得安装权限" : "需要安装权限";
        final String msg = deniedAfterReturn
                ? "尚未开启「安装未知应用」权限，无法打开系统安装程序。请在系统设置中允许后重试。"
                : "安装包已通过完整性校验。请先在系统设置中允许「极夜狂飙」安装未知应用，返回后将自动继续安装。";
        showUpdateInfoDialog(
                title,
                "版本 " + manifest.version,
                msg,
                manifest.forceUpdate ? "此版本为强制更新，需授予安装权限后完成升级。" : null,
                manifest.forceUpdate,
                false,
                "前往设置", v -> openUnknownAppSourcesSettings(manifest),
                manifest.forceUpdate ? null : "稍后",
                manifest.forceUpdate ? null : v -> {
                    pendingInstallManifest = null;
                    awaitingInstallPermission = false;
                    hideUpdateOverlay();
                });
    }

    private void beginInstallFlow(UpdateManifest manifest) {
        if (!isActivityAlive() || manifest == null) return;
        pendingInstallManifest = manifest;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                && !host.getPackageManager().canRequestPackageInstalls()) {
            showInstallPermissionDialog(manifest, false);
            return;
        }
        launchApkInstaller(manifest);
    }

    @SuppressWarnings("deprecation")
    private void openUnknownAppSourcesSettings(UpdateManifest manifest) {
        if (!isActivityAlive()) return;
        pendingInstallManifest = manifest;
        awaitingInstallPermission = true;
        try {
            final Intent intent = new Intent(
                    Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                    Uri.parse("package:" + host.getPackageName()));
            host.startActivityForResult(intent, REQUEST_INSTALL_PERMISSION);
        } catch (ActivityNotFoundException e) {
            try {
                host.startActivityForResult(new Intent(Settings.ACTION_SECURITY_SETTINGS),
                        REQUEST_INSTALL_PERMISSION);
            } catch (ActivityNotFoundException ignored) {
                awaitingInstallPermission = false;
                showUpdateInfoDialog(
                        "无法打开设置",
                        null,
                        "无法打开系统授权页，请手动在系统设置中允许本应用安装未知应用后重试。",
                        null,
                        manifest.forceUpdate,
                        false,
                        "重试安装", v -> beginInstallFlow(manifest),
                        manifest.forceUpdate ? null : "关闭",
                        manifest.forceUpdate ? null : v -> hideUpdateOverlay());
            }
        }
    }

    void handleReturnFromInstallPermission() {
        awaitingInstallPermission = false;
        final UpdateManifest manifest = pendingInstallManifest;
        if (!isActivityAlive() || manifest == null) {
            return;
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O
                && !host.getPackageManager().canRequestPackageInstalls()) {
            showInstallPermissionDialog(manifest, true);
            return;
        }
        final boolean started = updateManager.verifyDownloadedApk(manifest, new UpdateManager.VerifyCallback() {
            @Override
            public void onVerified(UpdateManifest verifiedManifest) {
                if (!isActivityAlive()) return;
                launchApkInstaller(verifiedManifest);
            }

            @Override
            public void onVerifyFailed(UpdateManifest failedManifest, String chineseMessage) {
                if (!isActivityAlive()) return;
                showUpdateInfoDialog(
                        "安装校验失败",
                        "版本 " + failedManifest.version,
                        chineseMessage,
                        null,
                        failedManifest.forceUpdate,
                        false,
                        "重新下载", v -> updateManager.startDownload(failedManifest),
                        failedManifest.forceUpdate ? null : "关闭",
                        failedManifest.forceUpdate ? null : v -> hideUpdateOverlay());
            }
        });
        if (started) {
            showVerifyingDialog(manifest);
        } else {
            showUpdateInfoDialog(
                    "无法校验安装包",
                    "版本 " + manifest.version,
                    "当前更新任务仍在处理中，请稍后重试安装。",
                    null,
                    manifest.forceUpdate,
                    false,
                    "重试安装", v -> beginInstallFlow(manifest),
                    manifest.forceUpdate ? null : "关闭",
                    manifest.forceUpdate ? null : v -> hideUpdateOverlay());
        }
    }

    private void launchApkInstaller(UpdateManifest manifest) {
        if (!isActivityAlive() || manifest == null) return;
        if (!UpdateApkProvider.getApkFile(host).isFile()) {
            showUpdateInfoDialog(
                    "安装包不存在",
                    null,
                    "已下载的安装包已被系统清理，请重新下载更新。",
                    null,
                    manifest.forceUpdate,
                    false,
                    "重新下载", v -> updateManager.startDownload(manifest),
                    manifest.forceUpdate ? null : "关闭",
                    manifest.forceUpdate ? null : v -> hideUpdateOverlay());
            return;
        }
        try {
            final Uri apkUri = UpdateApkProvider.getApkUri(host);
            final Intent installIntent = new Intent(Intent.ACTION_VIEW);
            installIntent.setDataAndType(apkUri, UpdateApkProvider.APK_MIME_TYPE);
            installIntent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            installIntent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            installIntent.setClipData(ClipData.newRawUri("update_apk", apkUri));
            host.startActivity(installIntent);

            if (manifest.forceUpdate) {
                // 强制更新时底层保持更新对话框，防止从系统安装页取消后绕过
                showUpdateAvailableDialog(manifest);
            } else {
                hideUpdateOverlay();
            }
        } catch (ActivityNotFoundException | SecurityException e) {
            showUpdateInfoDialog(
                    "无法启动安装程序",
                    null,
                    "系统无法打开安装界面，请稍后重试或检查系统安装权限设置。",
                    null,
                    manifest.forceUpdate,
                    false,
                    "重试安装", v -> beginInstallFlow(manifest),
                    manifest.forceUpdate ? null : "关闭",
                    manifest.forceUpdate ? null : v -> hideUpdateOverlay());
        }
    }

    final UpdateManager.Listener updateListener = new UpdateManager.Listener() {
        @Override
        public void onCheckStarted(boolean manual) {
            if (!isActivityAlive()) return;
            if (manual) {
                showCheckingDialog();
            }
        }

        @Override
        public void onUpToDate(boolean manual, String currentVersion) {
            if (!isActivityAlive()) return;
            forceUpdateRequired = false;
            latestAvailableManifest = null;
            pendingAutoUpdatePrompt = false;
            if (updateButton != null) {
                updateButton.setText("检查更新");
            }
            if (manual) {
                showUpdateInfoDialog(
                        "已是最新版本",
                        "当前版本 " + currentVersion,
                        "当前已安装最新版本，无需更新。",
                        null,
                        false,
                        false,
                        "确定", v -> hideUpdateOverlay(),
                        null, null);
            }
        }

        @Override
        public void onUpdateAvailable(boolean manual, UpdateManifest manifest) {
            if (!isActivityAlive()) return;
            latestAvailableManifest = manifest;
            forceUpdateRequired = manifest.forceUpdate;
            if (updateButton != null) {
                updateButton.setText("发现新版本");
            }
            if (!manual && host.gameState != STATE_MENU) {
                if (manifest.forceUpdate) {
                    nativeToMenu();
                    host.refreshState();
                    showUpdateAvailableDialog(manifest);
                } else {
                    pendingAutoUpdatePrompt = true;
                }
                return;
            }
            showUpdateAvailableDialog(manifest);
        }

        @Override
        public void onCheckFailed(boolean manual, String chineseMessage) {
            if (!isActivityAlive()) return;
            if (!manual) {
                // 自动检查失败静默处理，不打扰玩家进入游戏
                return;
            }
            showUpdateInfoDialog(
                    "检查更新失败",
                    null,
                    chineseMessage,
                    null,
                    false,
                    false,
                    "重试", v -> onManualCheckUpdateClicked(),
                    "关闭", v -> hideUpdateOverlay());
        }

        @Override
        public void onDownloadStarted(UpdateManifest manifest) {
            if (!isActivityAlive()) return;
            showDownloadProgressDialog(manifest);
        }

        @Override
        public void onDownloadProgress(long downloadedBytes, long totalBytes, int percent) {
            if (!isActivityAlive() || updateOverlay == null
                    || updateOverlay.getVisibility() != View.VISIBLE) {
                return;
            }
            updateProgressBar.setProgress(percent);
            updateProgressText.setText("已下载 " + percent + "%（"
                    + UpdateManifest.formatSizeMb(downloadedBytes) + " / "
                    + UpdateManifest.formatSizeMb(totalBytes) + "）");
        }

        @Override
        public void onVerifying(UpdateManifest manifest) {
            if (!isActivityAlive()) return;
            showVerifyingDialog(manifest);
        }

        @Override
        public void onDownloadVerified(UpdateManifest manifest) {
            if (!isActivityAlive()) return;
            beginInstallFlow(manifest);
        }

        @Override
        public void onDownloadCancelled(UpdateManifest manifest) {
            if (!isActivityAlive()) return;
            if (manifest != null && manifest.forceUpdate) {
                showUpdateAvailableDialog(manifest);
            } else {
                hideUpdateOverlay();
            }
        }

        @Override
        public void onDownloadFailed(UpdateManifest manifest, String chineseMessage) {
            if (!isActivityAlive()) return;
            final boolean forced = manifest != null && manifest.forceUpdate;
            showUpdateInfoDialog(
                    "更新失败",
                    manifest != null ? ("版本 " + manifest.version) : null,
                    chineseMessage,
                    forced ? "此版本为强制更新，请重新下载完成升级。" : null,
                    forced,
                    false,
                    "重新下载", v -> {
                        if (manifest != null) {
                            updateManager.startDownload(manifest);
                        }
                    },
                    forced ? null : "关闭",
                    forced ? null : v -> hideUpdateOverlay());
        }
    };

}
