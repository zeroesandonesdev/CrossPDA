plugins {
    alias(libs.plugins.kotlin.jvm)
    alias(libs.plugins.kotlin.compose)
    alias(libs.plugins.compose.multiplatform)
}

kotlin {
    jvmToolchain(17)
}

dependencies {
    implementation(project(":shared"))
    implementation(compose.desktop.currentOs)
}

compose.desktop {
    application {
        mainClass = "org.crosspda.hub.desktop.MainKt"
        nativeDistributions {
            packageName = "CrossPDA Hub"
            packageVersion = "1.0.0"
        }
    }
}
