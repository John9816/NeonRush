#!/usr/bin/env bash
# NeonRush（极夜狂飙）在线更新发布脚本（Cloudflare R2 -> dl.751152.xyz/neonrush/）
#
# 约束：
# - 仅上传到桶 duckmusic-apk 的 neonrush/ 前缀，绝不触碰 updates/ 前缀。
# - 从 ~/.config/cloudflare/token 与 ~/.config/cloudflare/account 读取凭据，绝不硬编码或打印 token。
# - 先上传 APK，成功后再上传 latest.json，随后 curl 校验两个直链均返回 HTTP 200。

set -euo pipefail

BUCKET="duckmusic-apk"
KEY_PREFIX="neonrush"
CDN_BASE="https://dl.751152.xyz"
TOKEN_FILE="${HOME}/.config/cloudflare/token"
ACCOUNT_FILE="${HOME}/.config/cloudflare/account"

usage() {
    cat <<'EOF'
用法：
  scripts/publish-dl.sh \
    --apk <APK路径> \
    --version <版本号，如 1.1.0> \
    --version-code <正整数，如 2> \
    --description <中文更新说明> \
    [--force]

参数说明：
  --apk           已签名的 release APK 本地路径（必填）
  --version       版本号，对应 versionName，如 1.1.0（必填）
  --version-code  版本代号，对应 versionCode，正整数，如 2（必填）
  --description   中文更新说明（必填）
  --force         可选，开启强制更新（默认 false）
  -h, --help      显示本帮助信息

凭据文件（需预先创建，不提交到仓库）：
  ~/.config/cloudflare/token    Cloudflare API Token（需具备 R2 对象写入权限）
  ~/.config/cloudflare/account  Cloudflare Account ID
EOF
}

APK_PATH=""
VERSION=""
VERSION_CODE=""
DESCRIPTION=""
FORCE_UPDATE="false"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --apk)
            APK_PATH="${2:-}"
            shift 2
            ;;
        --version)
            VERSION="${2:-}"
            shift 2
            ;;
        --version-code)
            VERSION_CODE="${2:-}"
            shift 2
            ;;
        --description)
            DESCRIPTION="${2:-}"
            shift 2
            ;;
        --force)
            FORCE_UPDATE="true"
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "错误：未知参数：$1" >&2
            usage >&2
            exit 1
            ;;
    esac
done

if [[ -z "$APK_PATH" || -z "$VERSION" || -z "$VERSION_CODE" || -z "$DESCRIPTION" ]]; then
    echo "错误：缺少必填参数（需要 --apk、--version、--version-code、--description）。" >&2
    usage >&2
    exit 1
fi

if [[ ! -f "$APK_PATH" || ! -r "$APK_PATH" ]]; then
    echo "错误：APK 文件不存在或不可读：$APK_PATH" >&2
    exit 1
fi

if ! [[ "$VERSION" =~ ^[0-9]+(\.[0-9]+)*(-[A-Za-z0-9._-]+)?$ ]] || [[ "$VERSION" == *..* ]]; then
    echo "错误：版本号格式非法（仅允许数字、点及可选后缀，不含斜杠、空格或连续点号）：$VERSION" >&2
    exit 1
fi

if ! [[ "$VERSION_CODE" =~ ^[1-9][0-9]*$ ]]; then
    echo "错误：versionCode 必须为正整数：$VERSION_CODE" >&2
    exit 1
fi

if [[ ! -f "$TOKEN_FILE" || ! -r "$TOKEN_FILE" ]]; then
    echo "错误：未找到 Cloudflare API Token 文件：$TOKEN_FILE" >&2
    echo "请先创建该文件并写入具备 R2 写入权限的 API Token（建议权限 600）。" >&2
    exit 1
fi

if [[ ! -f "$ACCOUNT_FILE" || ! -r "$ACCOUNT_FILE" ]]; then
    echo "错误：未找到 Cloudflare Account ID 文件：$ACCOUNT_FILE" >&2
    echo "请先创建该文件并写入 Cloudflare Account ID。" >&2
    exit 1
fi

CF_TOKEN="$(tr -d '\r\n' < "$TOKEN_FILE")"
CF_ACCOUNT_ID="$(tr -d '\r\n' < "$ACCOUNT_FILE")"

if [[ -z "$CF_TOKEN" ]]; then
    echo "错误：Cloudflare API Token 文件为空：$TOKEN_FILE" >&2
    exit 1
fi

if [[ -z "$CF_ACCOUNT_ID" ]] || ! [[ "$CF_ACCOUNT_ID" =~ ^[A-Za-z0-9_-]+$ ]]; then
    echo "错误：Cloudflare Account ID 文件为空或格式非法：$ACCOUNT_FILE" >&2
    exit 1
fi

for cmd in curl python3; do
    if ! command -v "$cmd" >/dev/null 2>&1; then
        echo "错误：缺少必需命令：$cmd" >&2
        exit 1
    fi
done

if command -v sha256sum >/dev/null 2>&1; then
    APK_SHA256="$(sha256sum "$APK_PATH" | awk '{print tolower($1)}')"
elif command -v shasum >/dev/null 2>&1; then
    APK_SHA256="$(shasum -a 256 "$APK_PATH" | awk '{print tolower($1)}')"
else
    echo "错误：未找到 sha256sum 或 shasum 命令，无法计算 APK 校验值。" >&2
    exit 1
fi

if ! [[ "$APK_SHA256" =~ ^[0-9a-f]{64}$ ]]; then
    echo "错误：计算得到的 SHA-256 格式异常。" >&2
    exit 1
fi

APK_SIZE="$(wc -c < "$APK_PATH" | tr -d '[:space:]')"
if ! [[ "$APK_SIZE" =~ ^[1-9][0-9]*$ ]]; then
    echo "错误：APK 文件大小异常（为空或无法读取）。" >&2
    exit 1
fi

APK_OBJECT_KEY="${KEY_PREFIX}/NeonRush-v${VERSION}.apk"
MANIFEST_OBJECT_KEY="${KEY_PREFIX}/latest.json"

# 防御性检查：确保对象前缀严格属于 neonrush/，绝不触碰 updates/
if [[ "$APK_OBJECT_KEY" != neonrush/* || "$MANIFEST_OBJECT_KEY" != neonrush/* ]]; then
    echo "错误：对象键前缀越界，已中止发布。" >&2
    exit 1
fi

APK_PUBLIC_URL="${CDN_BASE}/${APK_OBJECT_KEY}"
MANIFEST_PUBLIC_URL="${CDN_BASE}/${MANIFEST_OBJECT_KEY}"

TMP_DIR="$(mktemp -d)"
CURL_AUTH_CFG="${TMP_DIR}/curl-auth.cfg"
MANIFEST_FILE="${TMP_DIR}/latest.json"
RESP_FILE="${TMP_DIR}/response.txt"
VERIFY_MANIFEST_FILE="${TMP_DIR}/verify-latest.json"

cleanup() {
    rm -rf "$TMP_DIR"
}
trap cleanup EXIT

# 通过权限为 600 的临时 curl 配置文件传入 Authorization 头，避免 token 出现在命令行参数或日志中
umask 077
printf 'header = "Authorization: Bearer %s"\n' "$CF_TOKEN" > "$CURL_AUTH_CFG"
chmod 600 "$CURL_AUTH_CFG"
unset CF_TOKEN

# 生成合法 UTF-8 JSON 清单
python3 -I - "$MANIFEST_FILE" "$VERSION" "$VERSION_CODE" "$APK_PUBLIC_URL" "$DESCRIPTION" "$FORCE_UPDATE" "$APK_SHA256" "$APK_SIZE" <<'PY'
import json
import sys

out_path, version, vcode_s, url, desc, force_s, sha256, size_s = sys.argv[1:9]
payload = {
    "version": version,
    "versionCode": int(vcode_s),
    "downloadUrl": url,
    "description": desc,
    "forceUpdate": force_s.lower() == "true",
    "sha256": sha256,
    "sizeBytes": int(size_s),
}
with open(out_path, "w", encoding="utf-8") as f:
    json.dump(payload, f, ensure_ascii=False, indent=2)
    f.write("\n")
PY

upload_r2_object() {
    local object_key="$1"
    local file_path="$2"
    local content_type="$3"
    local cache_control="${4:-}"
    local api_url="https://api.cloudflare.com/client/v4/accounts/${CF_ACCOUNT_ID}/r2/buckets/${BUCKET}/objects/${object_key}"

    local -a headers=(
        -H "Content-Type: ${content_type}"
    )
    if [[ -n "$cache_control" ]]; then
        headers+=(-H "Cache-Control: ${cache_control}")
    fi

    local http_code
    http_code="$(curl -sS -X PUT \
        --config "$CURL_AUTH_CFG" \
        "${headers[@]}" \
        --data-binary "@${file_path}" \
        -o "$RESP_FILE" \
        -w '%{http_code}' \
        "$api_url")"

    if [[ "$http_code" != "200" && "$http_code" != "201" ]]; then
        echo "错误：上传 ${object_key} 失败，HTTP 状态码：${http_code}" >&2
        if [[ -s "$RESP_FILE" ]]; then
            echo "响应摘要：$(head -c 512 "$RESP_FILE")" >&2
        fi
        exit 1
    fi
}

echo "准备发布 NeonRush v${VERSION}（versionCode=${VERSION_CODE}）"
echo "  APK 大小 ：${APK_SIZE} 字节"
echo "  SHA-256  ：${APK_SHA256}"
echo "  强制更新 ：${FORCE_UPDATE}"
echo "  目标桶   ：${BUCKET}（仅限 ${KEY_PREFIX}/ 前缀）"

echo "[1/4] 正在上传 APK 到 ${APK_OBJECT_KEY} ..."
upload_r2_object "$APK_OBJECT_KEY" "$APK_PATH" "application/vnd.android.package-archive" "public, max-age=31536000, immutable"

echo "[2/4] 正在上传更新清单到 ${MANIFEST_OBJECT_KEY} ..."
upload_r2_object "$MANIFEST_OBJECT_KEY" "$MANIFEST_FILE" "application/json; charset=utf-8" "no-cache, max-age=0"

echo "[3/4] 正在校验 APK 直链可达性：${APK_PUBLIC_URL}"
APK_STATUS="$(curl -sS -I -L --max-redirs 3 -o /dev/null -w '%{http_code}' "$APK_PUBLIC_URL")"
if [[ "$APK_STATUS" != "200" ]]; then
    echo "错误：APK 直链校验失败，预期 HTTP 200，实际 ${APK_STATUS}（${APK_PUBLIC_URL}）" >&2
    exit 1
fi

echo "[4/4] 正在校验清单直链与内容：${MANIFEST_PUBLIC_URL}"
MANIFEST_STATUS="$(curl -sS -L --max-redirs 3 -H "Cache-Control: no-cache" -o "$VERIFY_MANIFEST_FILE" -w '%{http_code}' "$MANIFEST_PUBLIC_URL")"
if [[ "$MANIFEST_STATUS" != "200" ]]; then
    echo "错误：更新清单校验失败，预期 HTTP 200，实际 ${MANIFEST_STATUS}（${MANIFEST_PUBLIC_URL}）" >&2
    exit 1
fi

python3 -I - "$VERIFY_MANIFEST_FILE" "$VERSION" "$VERSION_CODE" "$APK_PUBLIC_URL" "$APK_SHA256" "$APK_SIZE" <<'PY'
import json
import sys

path, version, vcode_s, url, sha256, size_s = sys.argv[1:7]
with open(path, "r", encoding="utf-8") as f:
    data = json.load(f)

expected = {
    "version": version,
    "versionCode": int(vcode_s),
    "downloadUrl": url,
    "sha256": sha256,
    "sizeBytes": int(size_s),
}
for k, v in expected.items():
    if data.get(k) != v:
        sys.stderr.write(f"错误：线上 latest.json 字段 {k} 不一致：实际={data.get(k)!r}，预期={v!r}\n")
        sys.exit(1)
PY

echo "发布完成并验证通过："
echo "  清单地址：${MANIFEST_PUBLIC_URL}（HTTP 200）"
echo "  APK 直链：${APK_PUBLIC_URL}（HTTP 200）"
