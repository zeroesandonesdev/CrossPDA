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
        // IPv4 sockets: Java's default dual-stack listeners aren't forwarded by WSL2's localhost
        // forwarding (NAT mode), and the device only speaks IPv4.
        jvmArgs += "-Djava.net.preferIPv4Stack=true"
        nativeDistributions {
            packageName = "CrossPDA Hub"
            packageVersion = "1.0.0"
        }
    }
}
