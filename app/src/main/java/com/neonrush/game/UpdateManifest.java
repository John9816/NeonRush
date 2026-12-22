package com.neonrush.game;

import java.net.URI;
import java.net.URISyntaxException;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

/**
 * 在线更新清单（纯 Java，无 Android 或第三方依赖，便于 JVM 单元测试）。
 *
 * 清单地址固定为 https://dl.751152.xyz/neonrush/latest.json，
 * 字段包含 version、versionCode、downloadUrl、description、forceUpdate、sha256、sizeBytes。
 */
public final class UpdateManifest {

    public static final String MANIFEST_URL = "https://dl.751152.xyz/neonrush/latest.json";
    public static final String ALLOWED_HOST = "dl.751152.xyz";
    public static final String ALLOWED_PATH_PREFIX = "/neonrush/";
    public static final String PROVIDER_APK_ENCODED_PATH = "/update/neonrush-update.apk";

    public static final int MAX_MANIFEST_BYTES = 64 * 1024;
    public static final long MAX_APK_BYTES = 1024L * 1024L * 1024L; // 1 GiB upper sanity cap

    private static final int MAX_JSON_DEPTH = 16;

    public final String version;
    public final int versionCode;
    public final String downloadUrl;
    public final String description;
    public final boolean forceUpdate;
    public final String sha256;
    public final long sizeBytes;

    public UpdateManifest(
            String version,
            int versionCode,
            String downloadUrl,
            String description,
            boolean forceUpdate,
            String sha256,
            long sizeBytes) {
        this.version = version;
        this.versionCode = versionCode;
        this.downloadUrl = downloadUrl;
        this.description = description;
        this.forceUpdate = forceUpdate;
        this.sha256 = sha256;
        this.sizeBytes = sizeBytes;
    }

    /** 解析或校验失败时抛出，消息均为面向用户/日志的中文说明。 */
    public static final class ParseException extends Exception {
        private static final long serialVersionUID = 1L;
        public ParseException(String message) {
            super(message);
        }
    }

    // ------------------------------------------------------------ 版本比较
    public static int compareVersionCode(long remoteVersionCode, long currentVersionCode) {
        return Long.compare(remoteVersionCode, currentVersionCode);
    }

    public static boolean hasUpdate(long remoteVersionCode, long currentVersionCode) {
        return compareVersionCode(remoteVersionCode, currentVersionCode) > 0;
    }

    public boolean isNewerThan(long currentVersionCode) {
        return hasUpdate(this.versionCode, currentVersionCode);
    }

    // ------------------------------------------------------------ 安全校验
    /**
     * 仅允许 https、host 为 dl.751152.xyz、无 userInfo、默认 443 端口、
     * 路径以 /neonrush/ 开头且不含路径穿越的下载链接。
     */
    public static boolean isValidDownloadUrl(String url) {
        if (url == null || url.isEmpty() || url.length() > 2048) {
            return false;
        }
        for (int i = 0; i < url.length(); i++) {
            char c = url.charAt(i);
            if (c <= 0x20 || c == 0x7F || c == '\\') {
                return false;
            }
        }
        final URI uri;
        try {
            uri = new URI(url);
        } catch (URISyntaxException e) {
            return false;
        }
        if (!"https".equalsIgnoreCase(uri.getScheme())) {
            return false;
        }
        if (uri.getRawUserInfo() != null) {
            return false;
        }
        final String host = uri.getHost();
        if (host == null || !ALLOWED_HOST.equalsIgnoreCase(host)) {
            return false;
        }
        final int port = uri.getPort();
        if (port != -1 && port != 443) {
            return false;
        }
        final String rawPath = uri.getRawPath();
        final String decodedPath = uri.getPath();
        if (rawPath == null || decodedPath == null) {
            return false;
        }
        if (!rawPath.startsWith(ALLOWED_PATH_PREFIX) || !decodedPath.startsWith(ALLOWED_PATH_PREFIX)) {
            return false;
        }
        if (rawPath.length() <= ALLOWED_PATH_PREFIX.length() || rawPath.endsWith("/")) {
            return false;
        }
        final String lowerRaw = rawPath.toLowerCase(Locale.US);
        if (lowerRaw.contains("..") || lowerRaw.contains("%2e") || lowerRaw.contains("%2f") || lowerRaw.contains("%5c")) {
            return false;
        }
        return !decodedPath.contains("..");
    }

    /** 清单请求或重定向目标 URL 的安全校验（同域 HTTPS + /neonrush/ 前缀）。 */
    public static boolean isValidManifestUrl(String url) {
        return isValidDownloadUrl(url);
    }

    /** 校验 SHA-256 字符串：必须为 64 位小写十六进制字符。 */
    public static boolean isValidSha256(String sha256) {
        if (sha256 == null || sha256.length() != 64) {
            return false;
        }
        for (int i = 0; i < 64; i++) {
            char c = sha256.charAt(i);
            boolean digit = c >= '0' && c <= '9';
            boolean lowerHex = c >= 'a' && c <= 'f';
            if (!digit && !lowerHex) {
                return false;
            }
        }
        return true;
    }

    /** 常量时间比对两个合法 SHA-256 值。 */
    public static boolean matchesSha256(String expectedSha256, String actualSha256) {
        if (!isValidSha256(expectedSha256) || !isValidSha256(actualSha256)) {
            return false;
        }
        int diff = 0;
        for (int i = 0; i < 64; i++) {
            diff |= expectedSha256.charAt(i) ^ actualSha256.charAt(i);
        }
        return diff == 0;
    }

    /** 仅允许 ContentProvider 暴露固定的更新 APK 路径，杜绝路径穿越。 */
    public static boolean isAllowedProviderPath(String encodedPath) {
        return PROVIDER_APK_ENCODED_PATH.equals(encodedPath);
    }

    /** 字节数组转小写十六进制字符串。 */
    public static String bytesToHexLower(byte[] bytes) {
        if (bytes == null) {
            return "";
        }
        final char[] hex = "0123456789abcdef".toCharArray();
        final char[] out = new char[bytes.length * 2];
        for (int i = 0; i < bytes.length; i++) {
            int v = bytes[i] & 0xFF;
            out[i * 2] = hex[v >>> 4];
            out[i * 2 + 1] = hex[v & 0x0F];
        }
        return new String(out);
    }

    /** 字节数格式化为 MB 字符串（两位小数）。 */
    public static String formatSizeMb(long sizeBytes) {
        if (sizeBytes <= 0L) {
            return "0.00 MB";
        }
        double mb = sizeBytes / (1024.0 * 1024.0);
        return String.format(Locale.US, "%.2f MB", mb);
    }

    // ------------------------------------------------------------ 清单解析
    public static UpdateManifest parse(String json) throws ParseException {
        if (json == null || json.isEmpty()) {
            throw new ParseException("更新清单内容为空");
        }
        if (json.length() > MAX_MANIFEST_BYTES) {
            throw new ParseException("更新清单体积超出限制");
        }

        final Object root = new JsonParser(json).parseRoot();
        if (!(root instanceof Map<?, ?>)) {
            throw new ParseException("更新清单根节点必须是 JSON 对象");
        }
        @SuppressWarnings("unchecked")
        final Map<String, Object> obj = (Map<String, Object>) root;

        final String version = requireNonEmptyString(obj, "version");
        final long versionCodeLong = requirePositiveInteger(obj, "versionCode", Integer.MAX_VALUE);
        final String downloadUrl = requireNonEmptyString(obj, "downloadUrl");
        final String description = requireString(obj, "description");
        final boolean forceUpdate = requireBoolean(obj, "forceUpdate");
        final String sha256 = requireNonEmptyString(obj, "sha256");
        final long sizeBytes = requirePositiveInteger(obj, "sizeBytes", MAX_APK_BYTES);

        if (!isValidDownloadUrl(downloadUrl)) {
            throw new ParseException("下载地址未通过安全校验（仅允许 https://dl.751152.xyz/neonrush/）");
        }
        if (!isValidSha256(sha256)) {
            throw new ParseException("更新清单 sha256 格式无效（需为 64 位小写十六进制）");
        }

        return new UpdateManifest(
                version,
                (int) versionCodeLong,
                downloadUrl,
                description,
                forceUpdate,
                sha256,
                sizeBytes
        );
    }

    private static String requireString(Map<String, Object> obj, String key) throws ParseException {
        if (!obj.containsKey(key)) {
            throw new ParseException("更新清单缺少必填字段：" + key);
        }
        Object v = obj.get(key);
        if (!(v instanceof String)) {
            throw new ParseException("更新清单字段类型错误：" + key);
        }
        return (String) v;
    }

    private static String requireNonEmptyString(Map<String, Object> obj, String key) throws ParseException {
        String s = requireString(obj, key).trim();
        if (s.isEmpty()) {
            throw new ParseException("更新清单字段不能为空：" + key);
        }
        return s;
    }

    private static long requirePositiveInteger(Map<String, Object> obj, String key, long maxValue) throws ParseException {
        if (!obj.containsKey(key)) {
            throw new ParseException("更新清单缺少必填字段：" + key);
        }
        Object v = obj.get(key);
        if (!(v instanceof Long)) {
            throw new ParseException("更新清单字段必须为整数：" + key);
        }
        long n = (Long) v;
        if (n <= 0L || n > maxValue) {
            throw new ParseException("更新清单数值超出有效范围：" + key);
        }
        return n;
    }

    private static boolean requireBoolean(Map<String, Object> obj, String key) throws ParseException {
        if (!obj.containsKey(key)) {
            throw new ParseException("更新清单缺少必填字段：" + key);
        }
        Object v = obj.get(key);
        if (!(v instanceof Boolean)) {
            throw new ParseException("更新清单字段必须为布尔值：" + key);
        }
        return (Boolean) v;
    }

    // ------------------------------------------------------------ 最小 JSON 解析器
    private static final class JsonParser {
        private final String src;
        private final int len;
        private int pos;

        JsonParser(String src) {
            this.src = src;
            this.len = src.length();
        }

        Object parseRoot() throws ParseException {
            // 跳过可选 UTF-8 BOM
            if (pos < len && src.charAt(pos) == 0xFEFF) {
                pos++;
            }
            skipWhitespace();
            Object val = parseValue(0);
            skipWhitespace();
            if (pos != len) {
                throw new ParseException("更新清单存在多余尾部字符");
            }
            return val;
        }

        private Object parseValue(int depth) throws ParseException {
            if (depth > MAX_JSON_DEPTH) {
                throw new ParseException("更新清单嵌套层级过深");
            }
            skipWhitespace();
            if (pos >= len) {
                throw new ParseException("更新清单内容意外截断");
            }
            char c = src.charAt(pos);
            if (c == '{') {
                return parseObject(depth + 1);
            } else if (c == '[') {
                return parseArray(depth + 1);
            } else if (c == '"') {
                return parseString();
            } else if (c == 't') {
                expectLiteral("true");
                return Boolean.TRUE;
            } else if (c == 'f') {
                expectLiteral("false");
                return Boolean.FALSE;
            } else if (c == 'n') {
                expectLiteral("null");
                return null;
            } else if (c == '-' || (c >= '0' && c <= '9')) {
                return parseNumber();
            } else {
                throw new ParseException("更新清单包含非法字符");
            }
        }

        private Map<String, Object> parseObject(int depth) throws ParseException {
            pos++; // '{'
            Map<String, Object> map = new LinkedHashMap<>();
            skipWhitespace();
            if (pos < len && src.charAt(pos) == '}') {
                pos++;
                return map;
            }
            while (true) {
                skipWhitespace();
                if (pos >= len || src.charAt(pos) != '"') {
                    throw new ParseException("更新清单对象键必须为字符串");
                }
                String key = parseString();
                skipWhitespace();
                if (pos >= len || src.charAt(pos) != ':') {
                    throw new ParseException("更新清单缺少冒号分隔符");
                }
                pos++; // ':'
                Object value = parseValue(depth);
                map.put(key, value);
                skipWhitespace();
                if (pos >= len) {
                    throw new ParseException("更新清单对象未闭合");
                }
                char sep = src.charAt(pos++);
                if (sep == '}') {
                    return map;
                }
                if (sep != ',') {
                    throw new ParseException("更新清单对象分隔符无效");
                }
            }
        }

        private List<Object> parseArray(int depth) throws ParseException {
            pos++; // '['
            List<Object> list = new ArrayList<>();
            skipWhitespace();
            if (pos < len && src.charAt(pos) == ']') {
                pos++;
                return list;
            }
            while (true) {
                list.add(parseValue(depth));
                skipWhitespace();
                if (pos >= len) {
                    throw new ParseException("更新清单数组未闭合");
                }
                char sep = src.charAt(pos++);
                if (sep == ']') {
                    return list;
                }
                if (sep != ',') {
                    throw new ParseException("更新清单数组分隔符无效");
                }
            }
        }

        private String parseString() throws ParseException {
            pos++; // '"'
            StringBuilder sb = new StringBuilder();
            while (pos < len) {
                char c = src.charAt(pos++);
                if (c == '"') {
                    return sb.toString();
                }
                if (c < 0x20) {
                    throw new ParseException("更新清单字符串包含未转义控制字符");
                }
                if (c == '\\') {
                    if (pos >= len) {
                        throw new ParseException("更新清单转义序列未结束");
                    }
                    char esc = src.charAt(pos++);
                    switch (esc) {
                        case '"': sb.append('"'); break;
                        case '\\': sb.append('\\'); break;
                        case '/': sb.append('/'); break;
                        case 'b': sb.append('\b'); break;
                        case 'f': sb.append('\f'); break;
                        case 'n': sb.append('\n'); break;
                        case 'r': sb.append('\r'); break;
                        case 't': sb.append('\t'); break;
                        case 'u':
                            if (pos + 4 > len) {
                                throw new ParseException("更新清单 Unicode 转义不完整");
                            }
                            int code = 0;
                            for (int i = 0; i < 4; i++) {
                                int d = hexDigit(src.charAt(pos++));
                                if (d < 0) {
                                    throw new ParseException("更新清单 Unicode 转义非法");
                                }
                                code = (code << 4) | d;
                            }
                            sb.append((char) code);
                            break;
                        default:
                            throw new ParseException("更新清单包含非法转义字符");
                    }
                } else {
                    sb.append(c);
                }
            }
            throw new ParseException("更新清单字符串未闭合");
        }

        private Number parseNumber() throws ParseException {
            int start = pos;
            if (src.charAt(pos) == '-') {
                pos++;
            }
            if (pos >= len) {
                throw new ParseException("更新清单数字格式无效");
            }
            if (src.charAt(pos) == '0') {
                pos++;
                if (pos < len && src.charAt(pos) >= '0' && src.charAt(pos) <= '9') {
                    throw new ParseException("更新清单数字不能包含前导零");
                }
            } else if (src.charAt(pos) >= '1' && src.charAt(pos) <= '9') {
                while (pos < len && src.charAt(pos) >= '0' && src.charAt(pos) <= '9') {
                    pos++;
                }
            } else {
                throw new ParseException("更新清单数字格式无效");
            }

            boolean isFloat = false;
            if (pos < len && src.charAt(pos) == '.') {
                isFloat = true;
                pos++;
                int fracStart = pos;
                while (pos < len && src.charAt(pos) >= '0' && src.charAt(pos) <= '9') {
                    pos++;
                }
                if (pos == fracStart) {
                    throw new ParseException("更新清单小数格式无效");
                }
            }
            if (pos < len && (src.charAt(pos) == 'e' || src.charAt(pos) == 'E')) {
                isFloat = true;
                pos++;
                if (pos < len && (src.charAt(pos) == '+' || src.charAt(pos) == '-')) {
                    pos++;
                }
                int expStart = pos;
                while (pos < len && src.charAt(pos) >= '0' && src.charAt(pos) <= '9') {
                    pos++;
                }
                if (pos == expStart) {
                    throw new ParseException("更新清单指数格式无效");
                }
            }

            String token = src.substring(start, pos);
            try {
                if (isFloat) {
                    return Double.valueOf(token);
                }
                return Long.valueOf(token);
            } catch (NumberFormatException e) {
                throw new ParseException("更新清单数字超出范围");
            }
        }

        private void expectLiteral(String lit) throws ParseException {
            if (!src.startsWith(lit, pos)) {
                throw new ParseException("更新清单字面量格式无效");
            }
            pos += lit.length();
        }

        private void skipWhitespace() {
            while (pos < len) {
                char c = src.charAt(pos);
                if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                    pos++;
                } else {
                    break;
                }
            }
        }

        private static int hexDigit(char c) {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        }
    }
}
