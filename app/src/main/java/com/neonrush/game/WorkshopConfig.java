package com.neonrush.game;

import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;

/**
 * 汽车工坊改装配置、色卡表、SharedPreferences 持久化（使用独立 ws_* 键，不改动旧存档键）
 * 与车牌纹理渲染（256x64 ARGB，原生支持中文/字母/数字）。
 */
final class WorkshopConfig {

    static final int BODY_SU7 = 0;
    static final int BODY_LYNK08 = 1;
    static final int BODY_FERRARI458 = 2;
    static final int BODY_MODEL3 = 3;
    static final int BODY_MODELY = 4;
    static final String[] BODY_NAMES = {"小米 SU7 Ultra", "领克 08", "法拉利 458", "特斯拉 Model 3", "特斯拉 Model Y"};
    static final String[] BODY_SUBS = {"纯电轿跑", "混动 SUV", "V8 超跑", "纯电轿跑", "纯电 SUV"};

    // 交互能力与中文部件名（SU7 Ultra 仅左前门可独立开合）
    static boolean supportsDoors(int bodyModel) { return true; }
    static boolean supportsHood(int bodyModel) { return bodyModel != BODY_SU7; }
    static boolean supportsTrunk(int bodyModel) { return bodyModel != BODY_SU7; }
    static String hoodLabel(int bodyModel) {
        return (bodyModel == BODY_FERRARI458 || bodyModel == BODY_MODEL3 || bodyModel == BODY_MODELY)
                ? "前备箱" : "引擎盖";
    }
    static String trunkLabel(int bodyModel) {
        if (bodyModel == BODY_FERRARI458) return "引擎舱";
        if (bodyModel == BODY_MODELY) return "掀背尾门";
        return "后备箱";
    }

    // 12 款经典车漆（覆盖 SU7 经典色 + 领克 08 常见色 + 通用赛道色）
    static final String[] PAINT_NAMES = {
            "海湾蓝", "霞光紫", "橄榄绿", "熔岩橙", "寒武岩灰", "璀璨洋红",
            "珍珠白", "曜石黑", "晨曦金", "暮光紫", "旷野绿", "极速红"
    };
    static final int[] PAINT_RGBS = {
            0x1CA6D4, 0x8A5CA8, 0x5B7B58, 0xE8531E, 0x596573, 0xC82864,
            0xECEFF4, 0x1A1E26, 0xC49B56, 0x624A82, 0x3B5E4E, 0xD81E28
    };

    static final String[] WRAP_NAMES = {
            "纯色", "双色渐变", "赛车条纹", "碳纤黑", "哑光", "霓虹描边"
    };

    static final String[] SPOILER_NAMES = {
            "无", "竞速低翼", "街道尾翼", "双层赛道翼", "GT 巨翼"
    };

    static final String[] WHEEL_NAMES = {
            "原厂轮毂", "锻造多辐", "Work 竞速"
    };

    static final String[] WHEEL_COLOR_NAMES = {
            "亮银", "曜黑", "赛金", "古铜"
    };
    static final int[] WHEEL_COLOR_RGBS = {
            0xC8D1DD, 0x20242C, 0xD8AA46, 0x9C6B42
    };

    static final String[] UNDERGLOW_NAMES = {
            "关闭", "赛博青", "霓虹品红", "极夜紫", "毒液绿", "炽热橙"
    };
    static final int[] UNDERGLOW_RGBS = {
            0x3A4556, 0x00E8FF, 0xFF28A8, 0x9B3CFF, 0x22FF66, 0xFF7A18
    };

    static final String[] EXHAUST_NAMES = {
            "烈焰蓝", "暗影紫", "离子绿", "熔岩橙"
    };
    static final int[] EXHAUST_RGBS = {
            0x00B8FF, 0x9C2EFF, 0x18E868, 0xFF5A10
    };

    static final String[] PLATE_PRESETS = {
            "极A·88888", "沪A·SU700", "浙L·08088", "沪A·458GT", "沪A·M3888", "沪A·MY666", "粤B·NEON8"
    };

    static final String DEFAULT_PLATE = "极A·88888";
    static final int MAX_PLATE_LEN = 8;
    static final int PLATE_TEX_W = 256;
    static final int PLATE_TEX_H = 64;

    // 独立新存档键（绝不触碰 bestLap / sound / mode / car / track / autoThrottle）
    private static final String KEY_WS_BODY = "ws_body";
    private static final String KEY_WS_PAINT = "ws_paint";
    private static final String KEY_WS_WRAP = "ws_wrap";
    private static final String KEY_WS_SPOILER = "ws_spoiler";
    private static final String KEY_WS_WHEEL = "ws_wheel";
    private static final String KEY_WS_WHEEL_COLOR = "ws_wheel_color";
    private static final String KEY_WS_UNDERGLOW = "ws_underglow";
    private static final String KEY_WS_EXHAUST = "ws_exhaust";
    private static final String KEY_WS_PLATE = "ws_plate";

    int bodyModel;
    int paintIndex;
    int wrapStyle;
    int spoilerStyle;
    int wheelStyle;
    int wheelColor;
    int underglowColor;
    int exhaustColor;
    String plateText = DEFAULT_PLATE;

    WorkshopConfig copy() {
        final WorkshopConfig c = new WorkshopConfig();
        c.bodyModel = bodyModel;
        c.paintIndex = paintIndex;
        c.wrapStyle = wrapStyle;
        c.spoilerStyle = spoilerStyle;
        c.wheelStyle = wheelStyle;
        c.wheelColor = wheelColor;
        c.underglowColor = underglowColor;
        c.exhaustColor = exhaustColor;
        c.plateText = plateText;
        return c;
    }

    void sanitize() {
        bodyModel = clamp(bodyModel, 0, BODY_NAMES.length - 1);
        paintIndex = clamp(paintIndex, 0, PAINT_RGBS.length - 1);
        wrapStyle = clamp(wrapStyle, 0, WRAP_NAMES.length - 1);
        spoilerStyle = clamp(spoilerStyle, 0, SPOILER_NAMES.length - 1);
        wheelStyle = clamp(wheelStyle, 0, WHEEL_NAMES.length - 1);
        wheelColor = clamp(wheelColor, 0, WHEEL_COLOR_NAMES.length - 1);
        underglowColor = clamp(underglowColor, 0, UNDERGLOW_NAMES.length - 1);
        exhaustColor = clamp(exhaustColor, 0, EXHAUST_NAMES.length - 1);
        plateText = sanitizePlateText(plateText);
    }

    int paintRgb() {
        return PAINT_RGBS[clamp(paintIndex, 0, PAINT_RGBS.length - 1)];
    }

    String summaryLine() {
        return BODY_NAMES[clamp(bodyModel, 0, BODY_NAMES.length - 1)]
                + " · " + PAINT_NAMES[clamp(paintIndex, 0, PAINT_NAMES.length - 1)]
                + " · " + WRAP_NAMES[clamp(wrapStyle, 0, WRAP_NAMES.length - 1)];
    }

    static String sanitizePlateText(String raw) {
        if (raw == null) return DEFAULT_PLATE;
        final String trimmed = raw.replace('\n', ' ').replace('\r', ' ').trim();
        if (trimmed.isEmpty()) return DEFAULT_PLATE;
        final StringBuilder sb = new StringBuilder();
        int count = 0;
        for (int i = 0; i < trimmed.length() && count < MAX_PLATE_LEN; ) {
            final int cp = trimmed.codePointAt(i);
            i += Character.charCount(cp);
            if (!Character.isISOControl(cp)) {
                sb.appendCodePoint(cp);
                count++;
            }
        }
        return sb.length() == 0 ? DEFAULT_PLATE : sb.toString();
    }

    static WorkshopConfig load(SharedPreferences prefs) {
        final WorkshopConfig c = new WorkshopConfig();
        if (prefs == null) {
            c.sanitize();
            return c;
        }
        c.bodyModel = prefs.getInt(KEY_WS_BODY, BODY_SU7);
        c.paintIndex = prefs.getInt(KEY_WS_PAINT, 0);
        c.wrapStyle = prefs.getInt(KEY_WS_WRAP, 0);
        c.spoilerStyle = prefs.getInt(KEY_WS_SPOILER, 0);
        c.wheelStyle = prefs.getInt(KEY_WS_WHEEL, 0);
        c.wheelColor = prefs.getInt(KEY_WS_WHEEL_COLOR, 0);
        c.underglowColor = prefs.getInt(KEY_WS_UNDERGLOW, 0);
        c.exhaustColor = prefs.getInt(KEY_WS_EXHAUST, 0);
        c.plateText = prefs.getString(KEY_WS_PLATE, DEFAULT_PLATE);
        c.sanitize();
        return c;
    }

    void save(SharedPreferences prefs) {
        if (prefs == null) return;
        sanitize();
        prefs.edit()
                .putInt(KEY_WS_BODY, bodyModel)
                .putInt(KEY_WS_PAINT, paintIndex)
                .putInt(KEY_WS_WRAP, wrapStyle)
                .putInt(KEY_WS_SPOILER, spoilerStyle)
                .putInt(KEY_WS_WHEEL, wheelStyle)
                .putInt(KEY_WS_WHEEL_COLOR, wheelColor)
                .putInt(KEY_WS_UNDERGLOW, underglowColor)
                .putInt(KEY_WS_EXHAUST, exhaustColor)
                .putString(KEY_WS_PLATE, plateText)
                .apply();
    }

    /**
     * 将自定义车牌文字（支持中文/字母/数字）离屏绘制为 256x64 ARGB 像素数组，供原生 GL 上传。
     */
    static int[] renderPlatePixels(String text) {
        final String label = sanitizePlateText(text);
        final Bitmap bmp = Bitmap.createBitmap(PLATE_TEX_W, PLATE_TEX_H, Bitmap.Config.ARGB_8888);
        try {
            final Canvas canvas = new Canvas(bmp);
            final Paint bg = new Paint(Paint.ANTI_ALIAS_FLAG);
            bg.setShader(new LinearGradient(
                    0f, 0f, 0f, PLATE_TEX_H,
                    new int[]{0xFF0A274E, 0xFF0E3E78, 0xFF08203F},
                    new float[]{0f, 0.52f, 1f},
                    Shader.TileMode.CLAMP));
            final RectF rect = new RectF(2f, 2f, PLATE_TEX_W - 2f, PLATE_TEX_H - 2f);
            canvas.drawRoundRect(rect, 8f, 8f, bg);

            // 霓虹外框
            final Paint border = new Paint(Paint.ANTI_ALIAS_FLAG);
            border.setStyle(Paint.Style.STROKE);
            border.setStrokeWidth(3.0f);
            border.setColor(DesignTheme.CYAN);
            canvas.drawRoundRect(rect, 8f, 8f, border);

            // 细内框
            final Paint inner = new Paint(Paint.ANTI_ALIAS_FLAG);
            inner.setStyle(Paint.Style.STROKE);
            inner.setStrokeWidth(1.2f);
            inner.setColor(0xAAFFFFFF);
            canvas.drawRoundRect(new RectF(6f, 6f, PLATE_TEX_W - 6f, PLATE_TEX_H - 6f), 5f, 5f, inner);

            // 四个固定铆钉点
            final Paint bolt = new Paint(Paint.ANTI_ALIAS_FLAG);
            bolt.setColor(0x88CBEAFF);
            canvas.drawCircle(15f, 14f, 2.2f, bolt);
            canvas.drawCircle(PLATE_TEX_W - 15f, 14f, 2.2f, bolt);
            canvas.drawCircle(15f, PLATE_TEX_H - 14f, 2.2f, bolt);
            canvas.drawCircle(PLATE_TEX_W - 15f, PLATE_TEX_H - 14f, 2.2f, bolt);

            // 自适应字号，确保 8 个全角/半角字符都能清晰居中不裁切
            final Paint textPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
            textPaint.setColor(DesignTheme.TEXT_PRIMARY);
            textPaint.setTypeface(Typeface.create(Typeface.DEFAULT_BOLD, Typeface.BOLD));
            textPaint.setTextAlign(Paint.Align.CENTER);
            textPaint.setShadowLayer(4f, 0f, 1f, DesignTheme.SCRIM);

            float size = 34f;
            final float maxW = PLATE_TEX_W - 28f;
            textPaint.setTextSize(size);
            while (size > 16f && textPaint.measureText(label) > maxW) {
                size -= 2f;
                textPaint.setTextSize(size);
            }
            final Paint.FontMetrics fm = textPaint.getFontMetrics();
            final float baseline = PLATE_TEX_H * 0.5f - (fm.ascent + fm.descent) * 0.5f;
            canvas.drawText(label, PLATE_TEX_W * 0.5f, baseline, textPaint);

            final int[] pixels = new int[PLATE_TEX_W * PLATE_TEX_H];
            bmp.getPixels(pixels, 0, PLATE_TEX_W, 0, 0, PLATE_TEX_W, PLATE_TEX_H);
            return pixels;
        } finally {
            bmp.recycle();
        }
    }

    private static int clamp(int v, int lo, int hi) {
        return v < lo ? lo : (v > hi ? hi : v);
    }
}
