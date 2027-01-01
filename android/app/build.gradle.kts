// Vibe Machine for Android: a NativeActivity with a Java HTTPS bridge, the C app built by
// CMakeLists.txt, the 3DS romfs (drums.bin) as assets.
//
// Version: VM_VERSION (a tag like v0.2.0) gives versionName and versionCode.
// Signing: a release build is signed with the keystore VM_KEYSTORE names
// (VM_KEYSTORE_PASSWORD, VM_KEY_ALIAS, VM_KEY_PASSWORD); without one, with
// the debug key.

plugins {
    id("com.android.application")
}

val vmVersion = (System.getenv("VM_VERSION") ?: "v0.0.0-dev").removePrefix("v")
val vmVersionCode = vmVersion.substringBefore("-").split(".").map { it.toIntOrNull() ?: 0 }
    .let { (it.getOrElse(0) { 0 } * 1_000_000 + it.getOrElse(1) { 0 } * 1_000 + it.getOrElse(2) { 0 }).coerceAtLeast(1) }

val drums = rootProject.file("../romfs/drums.bin")

android {
    namespace = "io.github.noble1911.vibemachine"
    compileSdk = 35
    ndkVersion = "28.2.13676358"

    defaultConfig {
        applicationId = "io.github.noble1911.vibemachine"
        minSdk = 26  // AAudio
        targetSdk = 35
        versionCode = vmVersionCode
        versionName = vmVersion
        externalNativeBuild {
            cmake {
                arguments += "-DVM_VERSION=$vmVersion"  // HOME's ABOUT shows it
            }
        }
        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }
    }

    externalNativeBuild {
        cmake {
            path = file("CMakeLists.txt")
            version = "3.22.1"
        }
    }

    sourceSets["main"].assets.srcDirs(drums.parentFile, rootProject.file("assets"))  // (and the font)

    signingConfigs {
        val ks = System.getenv("VM_KEYSTORE")
        if (ks != null && file(ks).exists()) {
            create("release") {
                storeFile = file(ks)
                storePassword = System.getenv("VM_KEYSTORE_PASSWORD")
                keyAlias = System.getenv("VM_KEY_ALIAS")
                keyPassword = System.getenv("VM_KEY_PASSWORD")
            }
        }
    }

    buildTypes {
        debug {
            // A locally signed preview can sit alongside the store build.
            if (vmVersion.endsWith("-preview")) applicationIdSuffix = ".preview"
        }
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.findByName("release") ?: signingConfigs.getByName("debug")
        }
    }
}

// Without the drum kits' samples only the TR-808 plays: build them first
// (sh tools/make-drums.sh third_party/amy romfs/drums.bin, as the 3DS build does).
tasks.named("preBuild") {
    doFirst {
        if (!drums.exists()) throw GradleException("romfs/drums.bin is missing: run sh tools/make-drums.sh third_party/amy romfs/drums.bin")
    }
}
