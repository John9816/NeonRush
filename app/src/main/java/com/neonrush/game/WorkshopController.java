package com.neonrush.game;

import android.widget.Toast;

import static com.neonrush.game.MainActivity.*;

final class WorkshopController {
    private final MainActivity host;

    WorkshopController(MainActivity host) {
        this.host = host;
    }

    WorkshopOverlay workshopOverlay;
    WorkshopConfig savedWorkshop;
    WorkshopConfig activePreviewWorkshop;
    boolean nativeWorkshopApplied;
    String pushedPlateText;
    // ------------------------------------------------------------ workshop flow
    void applyWorkshopToNative(boolean forcePlate) {
        if (!nativeReady()) return;
        final WorkshopConfig cfg = activePreviewWorkshop != null ? activePreviewWorkshop : savedWorkshop;
        if (cfg == null) return;
        pushWorkshopToNative(cfg, forcePlate);
        nativeWorkshopApplied = true;
    }

    private void pushWorkshopToNative(WorkshopConfig cfg, boolean forcePlate) {
        if (cfg == null) return;
        cfg.sanitize();
        activePreviewWorkshop = cfg.copy();
        nativeSetWorkshopConfig(
                cfg.bodyModel,
                cfg.paintRgb(),
                cfg.wrapStyle,
                cfg.spoilerStyle,
                cfg.wheelStyle,
                cfg.wheelColor,
                cfg.underglowColor,
                cfg.exhaustColor);
        if (forcePlate || !cfg.plateText.equals(pushedPlateText)) {
            pushedPlateText = cfg.plateText;
            final int[] pixels = WorkshopConfig.renderPlatePixels(cfg.plateText);
            nativeSetPlateTexture(pixels, WorkshopConfig.PLATE_TEX_W, WorkshopConfig.PLATE_TEX_H);
        }
    }

    void equipBody(int body) {
        if (body < 0 || body >= WorkshopConfig.BODY_NAMES.length) return;
        savedWorkshop.bodyModel = body;
        savedWorkshop.save(host.prefs);
        pushWorkshopToNative(savedWorkshop, false);
        host.menu.refreshMenuVehicleBadge();
    }

    void openWorkshop() {
        if (host.update.forceUpdateRequired && host.update.latestAvailableManifest != null) {
            host.update.showUpdateAvailableDialog(host.update.latestAvailableManifest);
            return;
        }
        if (workshopOverlay == null || host.raceTransitionPending) return;
        pushWorkshopToNative(savedWorkshop, pushedPlateText == null);
        if (host.audio != null) host.audio.playCameraWhoosh();
        nativeEnterWorkshop();
        workshopOverlay.open(savedWorkshop);
        host.refreshState();
    }

    private void saveWorkshop(WorkshopConfig draft) {
        savedWorkshop = draft.copy();
        savedWorkshop.save(host.prefs);
        pushWorkshopToNative(savedWorkshop, true);
        host.menu.refreshMenuVehicleBadge();
        if (host.audio != null) host.audio.playModSave();
        if (workshopOverlay != null) workshopOverlay.close();
        nativeExitWorkshop();
        host.refreshState();
        Toast.makeText(host, "改装方案已保存", Toast.LENGTH_SHORT).show();
    }

    void cancelWorkshop() {
        pushWorkshopToNative(savedWorkshop, true);
        host.menu.refreshMenuVehicleBadge();
        if (host.audio != null) host.audio.playCameraWhoosh();
        if (workshopOverlay != null) workshopOverlay.close();
        nativeExitWorkshop();
        host.refreshState();
    }

    /** Reads the model info (or fallback data) and refreshes the menu labels. */
    void build() {
        workshopOverlay = new WorkshopOverlay(host, new WorkshopOverlay.Listener() {
            @Override public void onFeedback() { host.playUiFeedback(); }

            @Override
            public void onPreviewChanged(WorkshopConfig draft, boolean plateChanged) {
                pushWorkshopToNative(draft, plateChanged);
            }

            @Override
            public void onPartModified(int tabCategory) {
                try {
                    nativeWorkshopPartFeedback(tabCategory);
                } catch (Throwable ignored) {
                }
                if (host.audio != null) {
                    if (tabCategory == 0 || tabCategory == 3 || tabCategory == 4) {
                        host.audio.playModEquip();
                    } else {
                        host.audio.playModPaint();
                    }
                }
            }

            @Override
            public void onOrbitDrag(float dxRad, float dyRad) {
                nativeWorkshopDrag(dxRad, dyRad);
            }

            @Override
            public void onZoom(float deltaDist) {
                nativeWorkshopZoom(deltaDist);
            }

            @Override
            public void onInteractChanged(boolean doorsOpen, boolean hoodOpen, boolean trunkOpen, boolean lightsOn) {
                nativeWorkshopInteract(doorsOpen, hoodOpen, trunkOpen, lightsOn);
            }

            @Override
            public void onTabFocused(int tabIndex, boolean showExhaust) {
                nativeWorkshopFocus(tabIndex);
                nativeWorkshopShowExhaust(showExhaust);
            }

            @Override
            public void onSave(WorkshopConfig draft) {
                saveWorkshop(draft);
            }

            @Override
            public void onCancel() {
                cancelWorkshop();
            }

            @Override
            public void onImmersiveRestoreRequested() {
                host.setImmersive();
            }
        });
    }
}
