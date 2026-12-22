import com.neonrush.game.UpdateManifest;

/**
 * 在线更新纯逻辑 JVM 单元测试（零第三方依赖、不依赖 Android 运行时）。
 *
 * 编译与运行：
 *   ~/workspace/tools/android-toolchain/jdk17/bin/javac -d /tmp/neonrush-update-test \
 *       app/src/main/java/com/neonrush/game/UpdateManifest.java tests/UpdateManifestTest.java
 *   ~/workspace/tools/android-toolchain/jdk17/bin/java -cp /tmp/neonrush-update-test UpdateManifestTest
 */
public final class UpdateManifestTest {

    private static final String VALID_SHA256 =
            "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

    private static int passed = 0;

    public static void main(String[] args) throws Exception {
        testVersionComparison();
        testParseValidManifest();
        testParseExtraUnknownFieldsIgnored();
        testMissingRequiredFields();
        testInvalidTypesAndRanges();
        testDownloadUrlSecurityValidation();
        testSha256ValidationAndMatching();
        testProviderPathValidation();
        testMalformedJsonRejected();
        testFormatSizeMbAndHex();

        System.out.println("PASS: UpdateManifestTest (" + passed + " checks)");
    }

    private static void testVersionComparison() {
        check(UpdateManifest.hasUpdate(3, 2), "远程 3 > 本地 2 应判定为新版");
        check(UpdateManifest.compareVersionCode(3, 2) > 0, "compare(3, 2) > 0");

        check(!UpdateManifest.hasUpdate(2, 2), "远程 2 == 本地 2 不应提示更新");
        check(UpdateManifest.compareVersionCode(2, 2) == 0, "compare(2, 2) == 0");

        check(!UpdateManifest.hasUpdate(1, 2), "远程 1 < 本地 2 不应提示更新");
        check(UpdateManifest.compareVersionCode(1, 2) < 0, "compare(1, 2) < 0");

        UpdateManifest m = new UpdateManifest(
                "1.2.0", 3,
                "https://dl.751152.xyz/neonrush/NeonRush-v1.2.0.apk",
                "新增内容", false, VALID_SHA256, 4_194_304L);
        check(m.isNewerThan(2), "manifest v3 应高于本地 v2");
        check(!m.isNewerThan(3), "manifest v3 不应高于本地 v3");
        check(!m.isNewerThan(4), "manifest v3 不应高于本地 v4");
    }

    private static void testParseValidManifest() throws Exception {
        String json = ((char) 0xFEFF) + "{\n"
                + "  \"version\": \"1.1.0\",\n"
                + "  \"versionCode\": 2,\n"
                + "  \"downloadUrl\": \"https://dl.751152.xyz/neonrush/NeonRush-v1.1.0.apk\",\n"
                + "  \"description\": \"极夜霓虹城市街头上线\\n1. 新增氮气尾焰\\n2. 支持在线更新 \\\"dl\\\" \\u6d4b\\u8bd5\",\n"
                + "  \"forceUpdate\": true,\n"
                + "  \"sha256\": \"" + VALID_SHA256 + "\",\n"
                + "  \"sizeBytes\": 5242880\n"
                + "}\n";

        UpdateManifest m = UpdateManifest.parse(json);
        checkEquals("1.1.0", m.version, "version");
        checkEquals(2, m.versionCode, "versionCode");
        checkEquals("https://dl.751152.xyz/neonrush/NeonRush-v1.1.0.apk", m.downloadUrl, "downloadUrl");
        checkEquals("极夜霓虹城市街头上线\n1. 新增氮气尾焰\n2. 支持在线更新 \"dl\" 测试", m.description, "description");
        check(m.forceUpdate, "forceUpdate 应为 true");
        checkEquals(VALID_SHA256, m.sha256, "sha256");
        checkEquals(5242880L, m.sizeBytes, "sizeBytes");
    }

    private static void testParseExtraUnknownFieldsIgnored() throws Exception {
        String json = "{"
                + "\"version\":\"1.2.0\","
                + "\"versionCode\":3,"
                + "\"downloadUrl\":\"https://dl.751152.xyz/neonrush/NeonRush-v1.2.0.apk\","
                + "\"description\":\"常规优化\","
                + "\"forceUpdate\":false,"
                + "\"sha256\":\"" + VALID_SHA256 + "\","
                + "\"sizeBytes\":1048576,"
                + "\"extraMeta\":{\"tags\":[\"night\",\"city\"],\"nullable\":null,\"ratio\":1.5e2}"
                + "}";
        UpdateManifest m = UpdateManifest.parse(json);
        checkEquals("1.2.0", m.version, "extra fields version");
        check(!m.forceUpdate, "forceUpdate 应为 false");
    }

    private static void testMissingRequiredFields() {
        String[] fields = {"version", "versionCode", "downloadUrl", "description", "forceUpdate", "sha256", "sizeBytes"};
        for (String omit : fields) {
            String json = buildJsonOmitting(omit);
            expectParseFailure(json, "缺少字段 " + omit + " 应解析失败");
        }
    }

    private static void testInvalidTypesAndRanges() {
        // versionCode 非整数 / <= 0
        expectParseFailure(buildJsonWith("versionCode", "\"2\""), "字符串 versionCode 应拒绝");
        expectParseFailure(buildJsonWith("versionCode", "2.5"), "浮点 versionCode 应拒绝");
        expectParseFailure(buildJsonWith("versionCode", "0"), "versionCode=0 应拒绝");
        expectParseFailure(buildJsonWith("versionCode", "-1"), "负 versionCode 应拒绝");

        // sizeBytes <= 0 / 浮点 / 超上限
        expectParseFailure(buildJsonWith("sizeBytes", "0"), "sizeBytes=0 应拒绝");
        expectParseFailure(buildJsonWith("sizeBytes", "-100"), "负 sizeBytes 应拒绝");
        expectParseFailure(buildJsonWith("sizeBytes", "1024.5"), "浮点 sizeBytes 应拒绝");

        // forceUpdate 类型错误
        expectParseFailure(buildJsonWith("forceUpdate", "\"true\""), "字符串 forceUpdate 应拒绝");
        expectParseFailure(buildJsonWith("forceUpdate", "1"), "数字 forceUpdate 应拒绝");

        // version 空串
        expectParseFailure(buildJsonWith("version", "\"   \""), "空白 version 应拒绝");
    }

    private static void testDownloadUrlSecurityValidation() {
        // 合法地址
        check(UpdateManifest.isValidDownloadUrl("https://dl.751152.xyz/neonrush/NeonRush-v1.1.0.apk"),
                "标准 dl/neonrush HTTPS 地址应合法");
        check(UpdateManifest.isValidDownloadUrl("https://DL.751152.XYZ/neonrush/NeonRush-v1.2.0.apk"),
                "大写 host 同域 HTTPS 应合法");
        check(UpdateManifest.isValidDownloadUrl("https://dl.751152.xyz:443/neonrush/NeonRush-v1.1.0.apk"),
                "显式 443 端口应合法");

        // 非法协议 / 非法 host / 前缀越界 / 伪装 / 穿越
        String[] badUrls = {
                null,
                "",
                "http://dl.751152.xyz/neonrush/NeonRush-v1.1.0.apk",
                "https://evil.example.com/neonrush/NeonRush-v1.1.0.apk",
                "https://dl.751152.xyz.evil.com/neonrush/NeonRush-v1.1.0.apk",
                "https://sub.dl.751152.xyz/neonrush/NeonRush-v1.1.0.apk",
                "https://dl.751152.xyz@evil.com/neonrush/NeonRush-v1.1.0.apk",
                "https://user:pass@dl.751152.xyz/neonrush/NeonRush-v1.1.0.apk",
                "https://dl.751152.xyz:8443/neonrush/NeonRush-v1.1.0.apk",
                "https://dl.751152.xyz/updates/NeonRush-v1.1.0.apk",
                "https://dl.751152.xyz/neonrush/",
                "https://dl.751152.xyz/neonrush/../updates/other.apk",
                "https://dl.751152.xyz/neonrush/%2e%2e/updates/other.apk",
                "https://dl.751152.xyz/neonrush/a\\b.apk",
                "file:///data/local/tmp/a.apk"
        };
        for (String bad : badUrls) {
            check(!UpdateManifest.isValidDownloadUrl(bad), "非法 URL 必须拒绝: " + bad);
        }

        // 通过 parse() 集成拒绝非法 host
        expectParseFailure(
                buildJsonWith("downloadUrl", "\"https://evil.com/neonrush/NeonRush-v1.1.0.apk\""),
                "清单含非法 host 应解析失败");
        expectParseFailure(
                buildJsonWith("downloadUrl", "\"http://dl.751152.xyz/neonrush/NeonRush-v1.1.0.apk\""),
                "清单含明文 HTTP 应解析失败");
    }

    private static void testSha256ValidationAndMatching() {
        check(UpdateManifest.isValidSha256(VALID_SHA256), "合法 64 位小写 hex 应通过");
        check(!UpdateManifest.isValidSha256(null), "null sha256 应拒绝");
        check(!UpdateManifest.isValidSha256(""), "空 sha256 应拒绝");
        check(!UpdateManifest.isValidSha256(VALID_SHA256.substring(0, 63)), "63 位 sha256 应拒绝");
        check(!UpdateManifest.isValidSha256(VALID_SHA256 + "0"), "65 位 sha256 应拒绝");
        check(!UpdateManifest.isValidSha256(VALID_SHA256.toUpperCase()), "大写 sha256 应拒绝");
        check(!UpdateManifest.isValidSha256(VALID_SHA256.substring(0, 63) + "g"), "非十六进制字符应拒绝");

        check(UpdateManifest.matchesSha256(VALID_SHA256, VALID_SHA256), "相同 sha256 应匹配");
        String altered = VALID_SHA256.substring(0, 63) + "e";
        check(!UpdateManifest.matchesSha256(VALID_SHA256, altered), "不同 sha256 必须不匹配");
        check(!UpdateManifest.matchesSha256("", ""), "空串绝不可匹配");

        expectParseFailure(buildJsonWith("sha256", "\"\""), "空 sha256 清单应拒绝");
        expectParseFailure(buildJsonWith("sha256", "\"deadbeef\""), "过短 sha256 清单应拒绝");
        expectParseFailure(buildJsonWith("sha256", "\"" + VALID_SHA256.toUpperCase() + "\""),
                "大写 sha256 清单应拒绝");
    }

    private static void testProviderPathValidation() {
        check(UpdateManifest.isAllowedProviderPath("/update/neonrush-update.apk"),
                "固定更新 APK 路径应放行");
        String[] badPaths = {
                null,
                "",
                "/update/other.apk",
                "/update/../shared_prefs/apex.xml",
                "/update/%2e%2e/shared_prefs/apex.xml",
                "/update/neonrush-update.apk/extra",
                "//update/neonrush-update.apk",
                "/neonrush-update.apk"
        };
        for (String p : badPaths) {
            check(!UpdateManifest.isAllowedProviderPath(p), "非法 Provider 路径必须拒绝: " + p);
        }
    }

    private static void testMalformedJsonRejected() {
        expectParseFailure(null, "null JSON 应拒绝");
        expectParseFailure("", "空 JSON 应拒绝");
        expectParseFailure("[]", "数组根应拒绝");
        expectParseFailure("{not json}", "非法语法应拒绝");
        expectParseFailure(buildJsonWith("versionCode", "2") + " trailing", "尾部多余字符应拒绝");
        expectParseFailure("{\"version\":\"1.0\",", "截断 JSON 应拒绝");
    }

    private static void testFormatSizeMbAndHex() {
        checkEquals("5.00 MB", UpdateManifest.formatSizeMb(5L * 1024L * 1024L), "5 MB 格式化");
        checkEquals("0.00 MB", UpdateManifest.formatSizeMb(0L), "0 字节格式化");
        checkEquals("000a7fff", UpdateManifest.bytesToHexLower(new byte[]{0x00, 0x0a, 0x7f, (byte) 0xff}),
                "bytesToHexLower");
    }

    // ------------------------------------------------------------ helpers
    private static String buildJsonOmitting(String omitKey) {
        StringBuilder sb = new StringBuilder("{");
        boolean first = true;
        String[][] entries = {
                {"version", "\"1.1.0\""},
                {"versionCode", "2"},
                {"downloadUrl", "\"https://dl.751152.xyz/neonrush/NeonRush-v1.1.0.apk\""},
                {"description", "\"更新说明\""},
                {"forceUpdate", "false"},
                {"sha256", "\"" + VALID_SHA256 + "\""},
                {"sizeBytes", "2097152"}
        };
        for (String[] e : entries) {
            if (e[0].equals(omitKey)) continue;
            if (!first) sb.append(',');
            first = false;
            sb.append('"').append(e[0]).append("\":").append(e[1]);
        }
        sb.append('}');
        return sb.toString();
    }

    private static String buildJsonWith(String replaceKey, String rawJsonValue) {
        StringBuilder sb = new StringBuilder("{");
        String[][] entries = {
                {"version", "\"1.1.0\""},
                {"versionCode", "2"},
                {"downloadUrl", "\"https://dl.751152.xyz/neonrush/NeonRush-v1.1.0.apk\""},
                {"description", "\"更新说明\""},
                {"forceUpdate", "false"},
                {"sha256", "\"" + VALID_SHA256 + "\""},
                {"sizeBytes", "2097152"}
        };
        for (int i = 0; i < entries.length; i++) {
            if (i > 0) sb.append(',');
            String k = entries[i][0];
            String v = k.equals(replaceKey) ? rawJsonValue : entries[i][1];
            sb.append('"').append(k).append("\":").append(v);
        }
        sb.append('}');
        return sb.toString();
    }

    private static void expectParseFailure(String json, String label) {
        try {
            UpdateManifest.parse(json);
            throw new AssertionError("预期解析失败但成功了: " + label);
        } catch (UpdateManifest.ParseException expected) {
            passed++;
        }
    }

    private static void check(boolean cond, String label) {
        if (!cond) {
            throw new AssertionError("断言失败: " + label);
        }
        passed++;
    }

    private static void checkEquals(Object expected, Object actual, String label) {
        if (expected == null ? actual != null : !expected.equals(actual)) {
            throw new AssertionError("断言失败 [" + label + "]: expected=" + expected + ", actual=" + actual);
        }
        passed++;
    }
}
