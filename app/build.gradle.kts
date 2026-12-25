import org.gradle.api.GradleException
import java.util.Properties

plugins {
    id("com.android.application")
}

val keystorePropertiesFile = rootProject.file("keystore.properties")
val keystoreProperties = Properties()
val hasKeystoreConfig = keystorePropertiesFile.isFile
if (hasKeystoreConfig) {
    keystorePropertiesFile.inputStream().use { keystoreProperties.load(it) }
}

android {
    namespace = "com.neonrush.game"
    compileSdk = 36

    defaultConfig {
        applicationId = "com.neonrush.game"
        minSdk = 26
        targetSdk = 36
        versionCode = 11
        versionName = "1.4.1"
        testInstrumentationRunner = "com.neonrush.game.RaceControlInstrumentation"
        ndk {
            abiFilters += listOf("arm64-v8a")
        }
        externalNativeBuild {
            cmake {
                arguments += listOf("-DANDROID_STL=c++_static")
                cppFlags += listOf("-O2", "-fno-exceptions", "-fno-rtti")
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    signingConfigs {
        if (hasKeystoreConfig) {
            create("release") {
                val storeFilePath = keystoreProperties.getProperty("storeFile")?.trim().orEmpty()
                val storePwd = keystoreProperties.getProperty("storePassword")?.trim().orEmpty()
                val alias = keystoreProperties.getProperty("keyAlias")?.trim().orEmpty()
                val keyPwd = keystoreProperties.getProperty("keyPassword")?.trim().orEmpty()
                if (storeFilePath.isEmpty() || storePwd.isEmpty() || alias.isEmpty() || keyPwd.isEmpty()) {
                    throw GradleException(
                        "keystore.properties 缺少必要字段（需要 storeFile、storePassword、keyAlias、keyPassword）。"
                    )
                }
                val resolvedStoreFile = rootProject.file(storeFilePath)
                if (!resolvedStoreFile.isFile) {
                    throw GradleException(
                        "keystore.properties 指定的签名文件不存在: ${resolvedStoreFile.path}"
                    )
                }
                storeFile = resolvedStoreFile
                storePassword = storePwd
                keyAlias = alias
                keyPassword = keyPwd
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            if (hasKeystoreConfig) {
                signingConfig = signingConfigs.getByName("release")
            } else {
                logger.warn(
                    "警告：未找到 keystore.properties，release 构建将回退为未签名 APK（app-release-unsigned.apk），发布到 dl 前请配置签名。"
                )
            }
        }
        debug {
            isJniDebuggable = false
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
