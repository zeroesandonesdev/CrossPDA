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
    testImplementation(kotlin("test"))
    @OptIn(org.jetbrains.compose.ExperimentalComposeLibrary::class)
    testImplementation(compose.uiTest)
    // The shared tests' fake device (SyncHarness), for the hub-app sync scenarios (task 9.4).
    testImplementation(files(rootProject.layout.projectDirectory.dir("shared/build/classes/kotlin/jvm/test")).builtBy(":shared:compileTestKotlinJvm"))
    testImplementation(libs.kotlinx.serialization.json)
}

tasks.test {
    useJUnitPlatform()
    // UI tests open the shared fixture stores in place (design D1).
    val fixtures = rootProject.projectDir.resolve("../test/pim_fixtures")
    systemProperty("pimFixtures", fixtures.canonicalPath)
    inputs.dir(fixtures).withPropertyName("pimFixtures").withPathSensitivity(PathSensitivity.RELATIVE)
    systemProperty("java.awt.headless", "true")
    testLogging {
        events("failed")
        exceptionFormat = org.gradle.api.tasks.testing.logging.TestExceptionFormat.FULL
    }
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
