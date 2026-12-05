// Thumby Uploader: puts a game from this repo's site onto a Thumby over USB.
//
// No AndroidX and no libraries: platform widgets, the platform USB host API
// and HttpURLConnection. It is a tool, in the same spirit as tools/flasher
// (rule 13), and every dependency is one more thing a CI run can fail on.

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "io.github.rubentipparach.thumby"
    compileSdk = 34

    defaultConfig {
        applicationId = "io.github.rubentipparach.thumby"
        minSdk = 24
        targetSdk = 34
        versionCode = 1
        versionName = (project.findProperty("buildVersion") as String?) ?: "dev"
    }

    // Signed with a committed debug key, so every CI build carries the same
    // signature and installs over the last one. It protects nothing and is
    // not meant to: this is a sideloaded hobby tool, not a store release.
    signingConfigs {
        create("shared") {
            storeFile = file("../debug.keystore")
            storePassword = "android"
            keyAlias = "androiddebugkey"
            keyPassword = "android"
        }
    }

    buildTypes {
        getByName("debug") {
            signingConfig = signingConfigs.getByName("shared")
        }
        getByName("release") {
            isMinifyEnabled = false
            signingConfig = signingConfigs.getByName("shared")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
    }
}
